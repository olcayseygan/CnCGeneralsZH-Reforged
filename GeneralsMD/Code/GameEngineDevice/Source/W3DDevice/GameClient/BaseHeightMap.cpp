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

// FILE: Heightmap.cpp ////////////////////////////////////////////////
//-----------------------------------------------------------------------------
//                                                                          
//                       Westwood Studios Pacific.                          
//                                                                          
//                       Confidential Information                           
//                Copyright (C) 2001 - All Rights Reserved                  
//                                                                          
//-----------------------------------------------------------------------------
//
// Project:   RTS3
//
// File name: Heightmap.cpp
//
// Created:   Mark W., John Ahlquist, April/May 2001
//
// Desc:      Draw the terrain and scorchmarks in a scene.
//
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
//         Includes                                                      
//-----------------------------------------------------------------------------

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <chrono>
#include <assetmgr.h>
#include <texture.h>
#include <tri.h>
#include <colmath.h>
#include <coltest.h>
#include <rinfo.h>
#include <camera.h>
#include "d3dx9runtime.h"
#include "Common/BuildAssistant.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"

#include "GameClient/ObserverCamera.h"
#include "GameClient/TerrainVisual.h"
#include "GameClient/View.h"
#include "GameClient/Water.h"

#include "GameLogic/AIPathfind.h"
#include "GameLogic/GhostObject.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "W3DDevice/GameClient/W3DBibBuffer.h"
#include "W3DDevice/GameClient/W3DPropBuffer.h"
#include "W3DDevice/GameClient/W3DTreeBuffer.h"
#include "W3DDevice/GameClient/W3DGrassBuffer.h"
#include "W3DDevice/GameClient/W3DRoadBuffer.h"
#include "W3DDevice/GameClient/W3DBridgeBuffer.h"
#include "W3DDevice/GameClient/W3DCliffWallBuffer.h"
#include "W3DDevice/GameClient/W3DWaypointBuffer.h"
#include "W3DDevice/GameClient/W3DCustomEdging.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "GameLogic/TerrainHeightSampling.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "GameLogic/GameLogic.h"
#include "WW3D2/dx8wrapper.h"
#include "Platform/RenderEffects.h"
#include "WW3D2/light.h"
#include "WW3D2/scene.h"
#include "WW3D2/ww3d.h"
#include "W3DDevice/GameClient/W3DPoly.h"
#include "W3DDevice/GameClient/W3DCustomScene.h"

#include "Common/PerfTimer.h"
#include "Common/UnitTimings.h" //Contains the DO_UNIT_TIMINGS define jba.		 
#include "W3DDevice/GameClient/BaseHeightMap.h"

#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/FlatHeightMap.h"
#include "W3DDevice/GameClient/W3DSmudge.h"
#include "W3DDevice/GameClient/W3DSnow.h"
#include "W3DDevice/GameClient/TerrainSubdivide.h"
#include "GameLogic/DayNightCycle.h"
#include "W3DDevice/GameClient/TerrainSkirt.h"
#include "W3DDevice/GameClient/FoliagePlacement.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/Module/W3DTreeDraw.h"
#include "Common/MapObject.h"
#include "Common/TerrainTypes.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

extern FlatHeightMapRenderObjClass *TheFlatHeightMap;
extern HeightMapRenderObjClass *TheHeightMap;

//-----------------------------------------------------------------------------
//         Private Data                                                     
//-----------------------------------------------------------------------------
#define SC_DETAIL_BLEND ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
	ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_ENABLE, ShaderClass::DETAILCOLOR_SCALE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass detailOpaqueShader(SC_DETAIL_BLEND);

LogicHeightMapData BaseHeightMapRenderObjClass::s_logicHeights;

//-----------------------------------------------------------------------------
//         Global Functions & Data                                              
//-----------------------------------------------------------------------------
/// The one-of for the terrain rendering object.
BaseHeightMapRenderObjClass *TheTerrainRenderObject=NULL;

/** Entry point so that trees can be drawn at the appropriate point in the rendering pipe for 
    transparent objects. */
void DoTrees(RenderInfoClass & rinfo, Bool grass)
{
	if (TheTerrainRenderObject) {
		TheTerrainRenderObject->renderTrees(&rinfo.Camera, grass);
	}
}

/** The grass alone, ahead of DoTrees(rinfo, FALSE): the Ray Traced level's order (RTS3DScene::Flush). */
void DoGrass(RenderInfoClass & rinfo)
{
	if (TheTerrainRenderObject) {
		TheTerrainRenderObject->renderGrass(&rinfo.Camera);
	}
}

void oversizeTheTerrain(Int amount)
{
	if (TheTerrainRenderObject) 
	{
		TheTerrainRenderObject->oversizeTerrain(amount);
	}
}

#define DEFAULT_MAX_BATCH_SHORELINE_TILES		512	//maximum number of terrain tiles rendered per call (must fit in one VB)
#define DEFAULT_MAX_MAP_SHORELINE_TILES		4096	//default size of array allocated to hold all map shoreline tiles.

#define ADJUST_FROM_INDEX_TO_REAL(k) ((k-m_map->getBorderSizeInline())*MAP_XY_FACTOR)
inline Int IABS(Int x) {	if (x>=0) return x; return -x;};

//-----------------------------------------------------------------------------
//         Private Functions                                               
//-----------------------------------------------------------------------------

//=============================================================================
// BaseHeightMapRenderObjClass::freeMapResources
//=============================================================================
/** Frees the w3d resources used to draw the terrain. */
//=============================================================================
Int BaseHeightMapRenderObjClass::freeMapResources(void)
{
#ifdef DO_SCORCH
	freeScorchBuffers();
#endif
	freeSkirt();
	REF_PTR_RELEASE(m_vertexMaterialClass);
	REF_PTR_RELEASE(m_stageZeroTexture);
	REF_PTR_RELEASE(m_stageOneTexture);
	REF_PTR_RELEASE(m_stageTwoTexture);
	REF_PTR_RELEASE(m_stageThreeTexture);
	REF_PTR_RELEASE(m_destAlphaTexture);
	REF_PTR_RELEASE(m_map);

	return 0;
}

#ifdef DO_SCORCH
//=============================================================================
// BaseHeightMapRenderObjClass::drawScorches
//=============================================================================
/** Draws the scorch marks. */
//=============================================================================
void BaseHeightMapRenderObjClass::drawScorches(void)
{

	updateGroundMarks();
	updateScorches();
	if (m_curNumScorchIndices == 0) {
		drawCraters();
		return;
	}
	DX8Wrapper::Set_Shader(ShaderClass::_PresetAlphaShader);

	DX8Wrapper::Set_Texture(0,m_scorchTexture);
	if (Is_Hidden() == 0) {
		for (Int b = 0; b < SCORCH_BUFFERS; b++) {
			if (m_scorchIndices[b] == 0 || m_vertexScorch[b] == NULL || m_indexScorch[b] == NULL)
				continue;
			DX8Wrapper::Set_Index_Buffer(m_indexScorch[b],0);
			DX8Wrapper::Set_Vertex_Buffer(m_vertexScorch[b]);
			DX8Wrapper::Draw_Triangles(	0,m_scorchIndices[b]/3, 0,	m_scorchVertices[b]);
		}
	}
	drawCraters();
}

//=============================================================================
// BaseHeightMapRenderObjClass::drawCraters
//=============================================================================
/** Battle Marks' craters, after the scorches: the blast that burnt the ground also threw it open.  The
	* buffer is filled when a crater is added and never in between, so a frame with craters costs one draw.
	* ponytail: on the flat ground, which only another TerrainLOD in GameData.ini gives, the shroud is laid
	* before them as before the scorches, so both show in the fog there; renderBibs has the way out. */
//=============================================================================
void BaseHeightMapRenderObjClass::drawCraters(void)
{
	if (Is_Hidden()) {
		return;
	}
	if (!groundMarksOn()) {
		m_craters.clear();
		m_cratersBuilt = FALSE;
		return;
	}
	// made with the map's first frame and not at its first big blast, which has enough to draw
	if (!m_craterTexture) {
		m_craterTexture = NEW CraterTextureClass;
	} else if (m_craters.empty()) {
		return;
	}
	Vector3 sun(-TheGlobalData->m_terrainLightPos[0].x, -TheGlobalData->m_terrainLightPos[0].y, -TheGlobalData->m_terrainLightPos[0].z);
	if (sun.Length2() <= 0.0f) {
		sun.Set(0.0f, 0.0f, 1.0f);
	}
	sun.Normalize();
	m_craterTexture->bake(sun);
	if (m_craters.empty()) {
		return;
	}

	// the ground under them moved (a foundation flattened, the other shape picked): lie on the new one
	if (m_cratersRevision != m_drawnRevision) {
		m_cratersBuilt = FALSE;
	}
	if (!m_cratersBuilt) {
		m_cratersBuilt = TRUE;
		m_cratersRevision = m_drawnRevision;
		m_craterVertices = 0;
		m_craterIndices = 0;
		if (!m_vertexCrater) {
			m_vertexCrater = NEW_REF(DX8VertexBufferClass,(DX8_FVF_XYZDUV1,MAX_SCORCH_VERTEX,DX8VertexBufferClass::USAGE_DEFAULT));
			m_indexCrater = NEW_REF(DX8IndexBufferClass,(MAX_SCORCH_INDEX));
		}
		DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_indexCrater);
		DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexCrater);
		UnsignedShort *ib = lockIdxBuffer.Get_Index_Array();
		VertexFormatXYZDUV1 *vb = (VertexFormatXYZDUV1*)lockVtxBuffer.Get_Vertex_Array();
		if (ib == NULL || vb == NULL) {
			m_cratersBuilt = FALSE;	// a device gone away: try again next frame
			return;
		}
		struct Triangle { UnsignedShort corners[3]; };
		Triangle *const firstTriangle = (Triangle *)ib;
		for (Int i = 0; i < m_craters.held(); ++i) {
			// newest first, so when the pair is full it is the oldest that go without
			const GroundMarks::Crater &crater = m_craters.newest(i);
			if (crater.radius <= 0.0f) {
				continue;	// a bigger one dug over it
			}
			// ponytail: one 16-bit pair holds about 30 craters of radius 16 but only 5 of a nuke's 53 on the
			// subdivided ground, so the second half of it goes to craters already paling.  A second pair (as
			// the scorches have) if a match with many superweapons loses too many.
			const Real room = 2.0f * (1.0f - (Real)m_craterIndices / MAX_SCORCH_INDEX);
			const Real strength = min(GroundMarks::craterStrength(i), room);
			const Int diffuse = (REAL_TO_INT(255.0f * strength) << 24) | 0x00FFFFFF;
			// which shape by where it is, so a spot always looks the same
			const UnsignedInt spot = GroundMarks::craterSpotHash(crater.x, crater.y);
			const Int shape = (Int)(spot % GroundMarks::CRATER_VARIANTS);
			// in uv before the divide a disc is one unit; its slot starts (SLOT - DISC)/2 texels before it
			const Int slotsPerRow = GroundMarks::CRATER_TEXTURE_SIDE / GroundMarks::CRATER_SLOT_SIDE;
			const Real disc = (Real)GroundMarks::CRATER_DISC_SIDE;
			const Real margin = 0.5f * (GroundMarks::CRATER_SLOT_SIDE - GroundMarks::CRATER_DISC_SIDE);
			const Real uOffset = ((shape % slotsPerRow) * GroundMarks::CRATER_SLOT_SIDE + margin) / disc;
			const Real vOffset = ((shape / slotsPerRow) * GroundMarks::CRATER_SLOT_SIDE + margin) / disc;
			// the disc carries the thrown dirt past the bowl, and each blast is a little bigger or smaller
			const Real drawRadius = crater.radius * GroundMarks::CRATER_DRAW_SCALE * (0.85f + 0.3f * GroundMarks::craterUnit(spot >> 20));
			// one that finds no room is left out, and smaller ones after it still go in
			writeGroundDisc(vb, ib, m_craterVertices, m_craterIndices, Vector3(crater.x, crater.y, 0.0f),
				drawRadius, uOffset, vOffset, GroundMarks::CRATER_TEXTURE_SIDE / disc, diffuse);
		}
		// drawn the other way round, so a fresh crater's earth lies on an old one's and never under it
		std::reverse(firstTriangle, (Triangle *)ib);
	}
	if (m_craterIndices == 0) {
		return;
	}
	DX8Wrapper::Set_Shader(ShaderClass::_PresetAlphaShader);
	DX8Wrapper::Set_Texture(0, m_craterTexture);
	DX8Wrapper::Set_Index_Buffer(m_indexCrater, 0);
	DX8Wrapper::Set_Vertex_Buffer(m_vertexCrater);
	// the light flat ground stands in, the hour's own colour with it
	Vector3 light(TheGlobalData->m_terrainAmbient[0].red, TheGlobalData->m_terrainAmbient[0].green, TheGlobalData->m_terrainAmbient[0].blue);
	for (Int i = 0; i < TheGlobalData->m_numGlobalLights; ++i) {
		const RGBColor &diffuse = TheGlobalData->m_terrainDiffuse[i];
		light += max(0.0f, -TheGlobalData->m_terrainLightPos[i].z) * Vector3(diffuse.red, diffuse.green, diffuse.blue);
	}
	const unsigned oldTextureFactor = DX8Wrapper::Get_DX8_Render_State(D3DRS_TEXTUREFACTOR);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR,
		DX8Wrapper::Convert_Color(Vector3(min(light.X, 1.0f), min(light.Y, 1.0f), min(light.Z, 1.0f)), 1.0f));
	DX8Wrapper::Draw_Triangles(0, m_craterIndices/3, 0, m_craterVertices);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, oldTextureFactor);
}
#endif


//-----------------------------------------------------------------------------
//         Public Functions                                                
//-----------------------------------------------------------------------------

//=============================================================================
// BaseHeightMapRenderObjClass::~BaseHeightMapRenderObjClass
//=============================================================================
/** Destructor. Releases w3d assets. */
//=============================================================================
BaseHeightMapRenderObjClass::~BaseHeightMapRenderObjClass(void)
{
	freeMapResources();
	if (m_treeBuffer) {
		delete m_treeBuffer;
 		m_treeBuffer = NULL;
	}
	if (m_grassBuffer) {
		delete m_grassBuffer;
		m_grassBuffer = NULL;
	}
	if (m_propBuffer) {
		delete m_propBuffer;
 		m_propBuffer = NULL;
	}
	delete m_skirtTrees;
	m_skirtTrees = NULL;
	delete m_skirtProps;
	m_skirtProps = NULL;
	if (m_bibBuffer) {
		delete m_bibBuffer;
 		m_bibBuffer = NULL;
	}
#ifdef DO_ROADS
	if (m_roadBuffer) {
		delete m_roadBuffer;
 		m_roadBuffer = NULL;
	}
#endif
	if (m_bridgeBuffer) {
		delete m_bridgeBuffer;
	}
	delete m_cliffWalls;

	if( m_waypointBuffer )
	{
		delete m_waypointBuffer;
		m_waypointBuffer = NULL;
	}
	if (m_shroud) {
		delete m_shroud;
		m_shroud = NULL;
	}
	if (m_shoreLineTilePositions)	{
		delete [] m_shoreLineTilePositions;
		m_shoreLineTilePositions = NULL;
	}
	if (m_shoreLineSortInfos)
	{
		delete [] m_shoreLineSortInfos;
		m_shoreLineSortInfos = NULL;
	}
}

//=============================================================================
// BaseHeightMapRenderObjClass::BaseHeightMapRenderObjClass
//=============================================================================
/** Constructor. Mostly nulls out the member variables. */
//=============================================================================
BaseHeightMapRenderObjClass::BaseHeightMapRenderObjClass(void)
{
	m_x=0;
	m_y=0;
	m_needFullUpdate = false;
	m_hasDirtyRegion = false;
	m_dirtyRegion.lo.x = m_dirtyRegion.lo.y = m_dirtyRegion.hi.x = m_dirtyRegion.hi.y = 0;
	m_showImpassableAreas = false;
	m_updating = false;
	//Set height to the maximum value that can be stored.
	//We should refine this with actual value.
	m_maxHeight=(pow(256.0, sizeof(HeightSampleType))-1.0)*MAP_HEIGHT_SCALE;
	m_minHeight=0;
	m_shoreLineTilePositions=NULL;
	m_numShoreLineTiles=0;
	m_shoreLineSortInfos=NULL;
	m_shoreLineSortInfosSize=0;
	m_shoreLineSortInfosXMajor=TRUE;
	m_shoreLineTileSortMaxCoordinate=0;
	m_shoreLineTileSortMinCoordinate=0;
	m_numVisibleShoreLineTiles=0;
	m_shoreLineTilePositionsSize=0;
	m_currentMinWaterOpacity = -1.0f;

	m_vertexMaterialClass=NULL;
	m_stageZeroTexture=NULL;
	m_stageOneTexture=NULL;
	m_stageTwoTexture=NULL;
	m_stageThreeTexture=NULL;
	m_destAlphaTexture=NULL;
	m_map=NULL;
	m_depthFade.X = 0.0f;
	m_depthFade.Y = 0.0f;
	m_depthFade.Z = 0.0f;
	m_useDepthFade = false;
	m_staticDiffuseGeneration = 1;
	m_staticDiffuseStale = true;
	m_staticDiffuseFrame = 0;
	m_terrainContentVersion = 0;
	m_drawnRevision = 0;
	m_subdivided = FALSE;
	m_drawnHalfWidth = 0;
	m_drawnHalfHeight = 0;
	m_drawnHalfMap = NULL;
	m_drawnFlipWidth = 0;
	m_skirtIndices = NULL;
	m_skirtTexture = NULL;
	m_skirtStale = TRUE;
	m_skirtRelight = FALSE;
	m_skirtFadePending = FALSE;
	m_skirtFadeMirrored = FALSE;
	m_skirtBackdropPending = FALSE;
	m_skirtShrouded = FALSE;
	m_skirtShroudPending = FALSE;
	m_disableTextures = false;
	TheTerrainRenderObject = this;
	m_treeBuffer = NULL; 

	m_treeBuffer = NEW W3DTreeBuffer;

	m_grassBuffer = NEW W3DGrassBuffer(this);

	m_propBuffer = NULL;

	m_propBuffer = NEW W3DPropBuffer;

	m_skirtTrees = NEW W3DTreeBuffer;
	m_skirtTrees->setAlwaysVisible(TRUE);
	m_skirtProps = NEW W3DPropBuffer;
	m_skirtEdgeValid = FALSE;
	m_skirtSceneryStale = TRUE;
	m_skirtSceneryFrame = 0;


	m_bibBuffer = NULL;
	m_bibBuffer = NEW W3DBibBuffer;
	m_curImpassableSlope = 45.0f;	// default to 45 degrees.
	m_bridgeBuffer = NULL;
	m_bridgeBuffer = NEW W3DBridgeBuffer;
	m_cliffWalls = NEW W3DCliffWallBuffer;
	m_waypointBuffer = NEW W3DWaypointBuffer;
#ifdef DO_ROADS
	m_roadBuffer = NULL;
	m_roadBuffer = NEW W3DRoadBuffer;
#endif
#ifdef DO_SCORCH
	for (Int b = 0; b < SCORCH_BUFFERS; b++) {
		m_vertexScorch[b] = NULL;
		m_indexScorch[b] = NULL;
		m_scorchVertices[b] = 0;
		m_scorchIndices[b] = 0;
	}
	m_scorchTexture = NULL;
	m_craterTexture = NULL;
	m_vertexCrater = NULL;
	m_indexCrater = NULL;
	m_craterVertices = 0;
	m_craterIndices = 0;
	m_cratersRevision = 0;
	m_currentTextureLOD = 0;
	clearAllScorches();
#endif
#if defined(_DEBUG) || defined(_INTERNAL)
	if (TheGlobalData->m_shroudOn)
		m_shroud = NEW W3DShroud;
	else
		m_shroud = NULL;
#else
	m_shroud = NEW W3DShroud;
#endif
	DX8Wrapper::SetCleanupHook(this);
}

void BaseHeightMapRenderObjClass::setTextureLOD(Int lod)
{
	// Remembered because the scorch texture is thrown away and rebuilt on a device reset, and the
	// rebuilt one has to come back at the quality the player asked for rather than at full size.
	m_currentTextureLOD = lod;

	if (m_treeBuffer)
		m_treeBuffer->setTextureLOD(lod);
	if (m_skirtTrees)
		m_skirtTrees->setTextureLOD(lod);
	if (m_map)
		m_map->setTextureLOD(lod);
#ifdef DO_SCORCH
	// The terrain and the trees followed the texture quality setting and the scorch marks did not,
	// so on Low the ground went soft underneath craters that stayed sharp.
	applyScorchTextureLOD();
#endif
}

//=============================================================================
// BaseHeightMapRenderObjClass::applyScorchTextureLOD
//=============================================================================
/** Push the current texture quality into the scorch texture, whenever there is one. */
//=============================================================================
void BaseHeightMapRenderObjClass::applyScorchTextureLOD(void)
{
#ifdef DO_SCORCH
	if (m_scorchTexture && m_scorchTexture->Peek_D3D_Texture())
		m_scorchTexture->Peek_D3D_Texture()->SetLOD((UnsignedInt)m_currentTextureLOD);
#endif
}

//=============================================================================
// BaseHeightMapRenderObjClass::adjustTerrainLOD
//=============================================================================
/** Adjust the terrain Level Of Detail.  If adj > 0 , increases LOD 1 step, if 
adj < 0 decreases it one step, if adj==0, then just sets up for the current LOD */
//=============================================================================
void BaseHeightMapRenderObjClass::adjustTerrainLOD(Int adj) 
{
	if (adj>0 && TheGlobalData->m_terrainLOD<TERRAIN_LOD_MAX) TheWritableGlobalData->m_terrainLOD=(TerrainLOD)(TheGlobalData->m_terrainLOD+1);
	if (adj<0 && TheGlobalData->m_terrainLOD>TERRAIN_LOD_MIN) TheWritableGlobalData->m_terrainLOD=(TerrainLOD)(TheGlobalData->m_terrainLOD-1);

	if (TheGlobalData->m_terrainLOD ==TERRAIN_LOD_AUTOMATIC) {
		TheWritableGlobalData->m_terrainLOD=TERRAIN_LOD_MAX;
	}

	if (m_map==NULL) return;
	if (m_shroud)
		m_shroud->reset();	//need reset here since initHeightData will load new shroud.

	BaseHeightMapRenderObjClass *newROBJ = NULL;
	if (TheGlobalData->m_terrainLOD == TERRAIN_LOD_MAX) {
		newROBJ = TheHeightMap;
		if (newROBJ==NULL) {
			newROBJ = NEW_REF( HeightMapRenderObjClass, () );
		}
	}	else {
		newROBJ = TheFlatHeightMap;
		if (newROBJ==NULL) {
			newROBJ = NEW_REF( FlatHeightMapRenderObjClass, () );
		}
	}
	// This mode draws no terrain object at all.  Upstream deleted the branch along with the mode
	// itself; here the mode is still reachable from Options.ini, so the branch stays.
	if (TheGlobalData->m_terrainLOD == TERRAIN_LOD_STRETCH_CLOUDS)
		newROBJ = NULL;
	RTS3DScene *pMyScene = (RTS3DScene *)Scene;
	if (pMyScene) {
		pMyScene->Remove_Render_Object(this);
		pMyScene->Unregister(this, SceneClass::ON_FRAME_UPDATE);
		// add our terrain render object to the scene
		if (newROBJ) {
			pMyScene->Add_Render_Object( newROBJ );
			pMyScene->Register(newROBJ,SceneClass::ON_FRAME_UPDATE);
		}
	}

	if (newROBJ) {
		// the grass's grid goes across before initHeightData, which then finds this map classified:
		// a fresh one would bring grass back under the match's buildings, or, beside a tick, none
		if (newROBJ != this && newROBJ->m_grassBuffer && m_grassBuffer)
			newROBJ->m_grassBuffer->takeGrid(*m_grassBuffer);
		if (newROBJ != this) {
			newROBJ->m_unseenSites = m_unseenSites;
			newROBJ->m_unseenScorches = m_unseenScorches;
		}
		// apply the heightmap to the terrain render object
		newROBJ->initHeightData( m_map->getDrawWidth(),
																					 m_map->getDrawHeight(),
																					 m_map,
																					 NULL);
		TheTerrainRenderObject = newROBJ;
		newROBJ->staticLightingChanged();
		newROBJ->m_roadBuffer->loadRoads();
	}
	if (TheTacticalView) {
		TheTacticalView->setAngle(TheTacticalView->getAngle() + 1);
		TheTacticalView->setAngle(TheTacticalView->getAngle() - 1);
	}
}

//=============================================================================
// BaseHeightMapRenderObjClass::ReleaseResources
//=============================================================================
/** Releases all w3d assets, to prepare for Reset device call. */
//=============================================================================
void BaseHeightMapRenderObjClass::ReleaseResources(void)
{
	if (m_treeBuffer) {
		m_treeBuffer->freeTreeBuffers();
	}
	if (m_skirtTrees) {
		m_skirtTrees->freeTreeBuffers();
	}
	if (m_grassBuffer) {
		m_grassBuffer->freeGrassBuffers();	// made again by the next draw
	}
	if (m_bibBuffer) {
		m_bibBuffer->freeBibBuffers();
	}
	if (m_bridgeBuffer) {
		m_bridgeBuffer->freeBridgeBuffers();
	}
	m_cliffWalls->forget();	// grown again by the next draw

	if( m_waypointBuffer )
	{
		m_waypointBuffer->freeWaypointBuffers();
	}
	// We need to save the map.
	WorldHeightMap *pMap=NULL;
	REF_PTR_SET(pMap, m_map);
	freeMapResources();
	m_map = pMap; // ref_ptr_set has already incremented the ref count.
	if (TheWaterRenderObj)
		TheWaterRenderObj->ReleaseResources();
	if (TheTerrainTracksRenderObjClassSystem)
		TheTerrainTracksRenderObjClassSystem->ReleaseResources();
	if (TheW3DShadowManager)
		TheW3DShadowManager->ReleaseResources();
	if (m_shroud)
	{	m_shroud->reset();
		m_shroud->ReleaseResources();
	}

	if (TheSmudgeManager)
		TheSmudgeManager->ReleaseResources();

	if (TheSnowManager)
		((W3DSnowManager *)TheSnowManager)->ReleaseResources();

	//Release any resources that may be used by custom pixel/vertex shaders
	W3DShaderManager::shutdown();
#ifdef DO_ROADS
	if (m_roadBuffer) {
		m_roadBuffer->freeRoadBuffers();
	}		  
#endif
}

//=============================================================================
// BaseHeightMapRenderObjClass::ReAcquireResources
//=============================================================================
/** Reallocates all W3D assets after a reset.. */
//=============================================================================
void BaseHeightMapRenderObjClass::ReAcquireResources(void)
{
	W3DShaderManager::init();	//reaquire resources which may be needed by custom shaders
	m_skirtStale = TRUE;	// ReleaseResources freed it with the map's resources

	if (TheWaterRenderObj)
		TheWaterRenderObj->ReAcquireResources();

	if (TheTerrainTracksRenderObjClassSystem)
		TheTerrainTracksRenderObjClassSystem->ReAcquireResources();

	if (TheW3DShadowManager)
		TheW3DShadowManager->ReAcquireResources();
	if (m_shroud)
		m_shroud->ReAcquireResources();

	if (m_map)
	{
		this->initHeightData(m_x,m_y,m_map, NULL);
		// Tell lights to update next time through.
		m_needFullUpdate = true;
	}

	if (m_treeBuffer) {
		m_treeBuffer->allocateTreeBuffers();
	}
	if (m_skirtTrees) {
		m_skirtTrees->allocateTreeBuffers();	// filled again by the scenery initHeightData marked stale
	}
	if (m_bibBuffer) {
		m_bibBuffer->allocateBibBuffers();
	}
	if (m_bridgeBuffer) {
		m_bridgeBuffer->allocateBridgeBuffers();
	}

	if (TheSmudgeManager)
		TheSmudgeManager->ReAcquireResources();

	if (TheSnowManager)
		((W3DSnowManager *)TheSnowManager)->ReAcquireResources();

	//Waypoint buffers are done dynamically. One line, one node (just rendered multiple times accessing other data).
	//Internally creates it if needed.

#ifdef DO_ROADS
	if (m_roadBuffer) {
		m_roadBuffer->allocateRoadBuffers();
		m_roadBuffer->loadRoads();
	}
#endif

	if (TheTacticalView)
	{	TheTacticalView->forceRedraw();	//force map to update itself for the current camera position.
		//for some reason we need to do it twice otherwise we sometimes end up with a black map until
		//the player moves.
		TheTacticalView->forceRedraw();
	}
}

//=============================================================================
// BaseHeightMapRenderObjClass::doTheLight
//=============================================================================
/** Calculates the diffuse lighting for a vertex in the terrain, taking all of the
static lights into account as well.  It is possible to just use the normal in the 
vertex and let D3D do the lighting, but it is slower to render, and can only 
handle 4 lights at this point. */
//=============================================================================
void BaseHeightMapRenderObjClass::doTheLight(VERTEX_FORMAT *vb, Vector3*light, Vector3*normal, RefRenderObjListIterator *pLightsIterator, UnsignedByte alpha, Bool sunPerPixel)
{
#ifdef USE_NORMALS
	vb->nx = normal->X;
	vb->ny = normal->Y;
	vb->nz = normal->Z;
#else
	Real shadeR, shadeG, shadeB;
	Real shade;
	// only the first terrain light contributes to ambient.  Tiles that leave the sun to the pixel bake
	// the ambient the day and night cycle holds still for them, and the change rides on as a shader term
	// (DayNight_bakedTerrainAmbient: the live one whenever the cycle's light is not kept)
	const RGBColor ambient = DayNight_bakedTerrainAmbient(TheGlobalData->m_terrainAmbient[0], sunPerPixel);
	shadeR = ambient.red;
	shadeG = ambient.green;
	shadeB = ambient.blue;

	if (pLightsIterator) {
		for (pLightsIterator->First(); !pLightsIterator->Is_Done(); pLightsIterator->Next())
		{		
			LightClass *pLight = (LightClass*)pLightsIterator->Peek_Obj();
			Vector3 lightDirection(vb->x, vb->y, vb->z);
			Real factor = 1.0f;
			switch(pLight->Get_Type()) {
			case LightClass::POINT:
			case LightClass::SPOT: {
					Vector3 lightLoc = pLight->Get_Position();
					lightDirection -= lightLoc;
					double range, midRange;
					pLight->Get_Far_Attenuation_Range(midRange, range);
					if (vb->x < lightLoc.X-range) continue;
					if (vb->x > lightLoc.X+range) continue;
					if (vb->y < lightLoc.Y-range) continue;
					if (vb->y > lightLoc.Y+range) continue;
					Real dist = lightDirection.Length();
					if (dist >= range) continue;
					if (midRange < 0.1) continue;
#if 1
					factor = 1.0f - (dist - midRange) / (range - midRange);
#else
					// f = 1.0 / (atten0 + d*atten1 + d*d/atten2);
					if (fabs(range-midRange)<1e-5)	{
						// if the attenuation range is too small assume uniform with cutoff
						factor = 1.0;
					}	else  {
						factor = 1.0f/(0.1+dist/midRange + 5.0f*dist*dist/(range*range));
					}
#endif
					factor = WWMath::Clamp(factor,0.0f,1.0f);
				} 
				break;
			case LightClass::DIRECTIONAL:
				lightDirection = pLight->Get_Transform().Get_Z_Vector();
				factor = 1.0;
				break;
			};
			lightDirection.Normalize();
			Vector3 lightRay(-lightDirection.X, -lightDirection.Y, -lightDirection.Z);
			shade = Vector3::Dot_Product(lightRay, *normal); 
			shade *= factor;
			Vector3 diffuse;
			pLight->Get_Diffuse(&diffuse);
			Vector3 ambient;
			pLight->Get_Ambient(&ambient);
			if (shade > 1.0) shade = 1.0;
			if(shade < 0.0f) shade = 0.0f;
			shadeR += shade*diffuse.X;
			shadeG += shade*diffuse.Y;
			shadeB += shade*diffuse.Z;		
			shadeR += factor*ambient.X;
			shadeG += factor*ambient.Y;
			shadeB += factor*ambient.Z;		

		}
	} 
	// Add in global diffuse value.  Not under the sun per pixel, whose program adds it from a smooth
	// normal (TERRAIN_RELIGHT_SAMPLING) and then clamps and fades the sum the way the lines below do.
	// The fade then comes after everything the tiles hold, so a dynamic light the CPU relight adds
	// to them (doTheDynamicLight, when the lights are not per pixel) is faded under water too, where
	// the vertex path added it to a faded colour.  Accepted: it is light under water either way.
	const RGBColor *terrainDiffuse;
	for (Int lightIndex=0; !sunPerPixel && lightIndex < TheGlobalData->m_numGlobalLights; lightIndex++)
	{
		shade = Vector3::Dot_Product(light[lightIndex], *normal); 
		if (shade > 1.0) shade = 1.0;
		if(shade < 0.0f) shade = 0.0f;
		terrainDiffuse=&TheGlobalData->m_terrainDiffuse[lightIndex];
		shadeR += shade*terrainDiffuse->red;
		shadeG += shade*terrainDiffuse->green;
		shadeB += shade*terrainDiffuse->blue;
	}

	if (shadeR > 1.0) shadeR = 1.0;
	if(shadeR < 0.0f) shadeR = 0.0f;
	if (shadeG > 1.0) shadeG = 1.0;
	if(shadeG < 0.0f) shadeG = 0.0f;
	if (shadeB > 1.0) shadeB = 1.0;
	if(shadeB < 0.0f) shadeB = 0.0f;

	if (!sunPerPixel && m_useDepthFade && vb->z <= TheGlobalData->m_waterPositionZ)
	{	//height is below water level
		//reduce lighting values based on light fall off as it travels through water.
		float depthScale = (1.4f - vb->z)/TheGlobalData->m_waterPositionZ;
		shadeR *= 1.0f - depthScale * (1.0f-m_depthFade.X);
		shadeG *= 1.0f - depthScale * (1.0f-m_depthFade.Y);
		shadeB *= 1.0f - depthScale * (1.0f-m_depthFade.Z);
	}

	shadeR*=255.0f;
	shadeG*=255.0f;
	shadeB*=255.0f;
	vb->diffuse = REAL_TO_INT(shadeB) | (REAL_TO_INT(shadeG) << 8) | (REAL_TO_INT(shadeR) << 16) | ((Int)alpha << 24);
#endif
}

//=============================================================================
// BaseHeightMapRenderObjClass::updateMacroTexture
//=============================================================================
/** Updates the macro noise/lightmap texture (pass 3) */
//=============================================================================
void BaseHeightMapRenderObjClass::updateMacroTexture(AsciiString textureName)
{
	m_macroTextureName = textureName;
	// Release texture.
	REF_PTR_RELEASE(m_stageThreeTexture);
	// Reallocate texture.
	m_stageThreeTexture=NEW LightMapTerrainTextureClass(m_macroTextureName);	
}

//=============================================================================
// BaseHeightMapRenderObjClass::reset
//=============================================================================
/** Updates the macro noise/lightmap texture (pass 3) */
//=============================================================================
void BaseHeightMapRenderObjClass::reset(void)
{
	if (m_treeBuffer) {
		m_treeBuffer->clearAllTrees();
	}
	if (m_propBuffer) {
		m_propBuffer->clearAllProps();
	}
	if (m_skirtTrees) {
		m_skirtTrees->clearAllTrees();
	}
	if (m_skirtProps) {
		m_skirtProps->clearAllProps();
	}
	m_skirtSceneryStale = TRUE;
	m_skirtSceneryFrame = 0;
	if (m_grassBuffer) {
		m_grassBuffer->clear();
	}
	m_unseenSites.clear();
	m_unseenScorches.clear();
	clearAllScorches();
#ifdef TEST_CUSTOM_EDGING
	m_customEdging ->clearAllEdging();
#endif
#ifdef DO_ROADS
	if (m_roadBuffer) {
		m_roadBuffer->clearAllRoads();
	}
#endif
	if (m_bridgeBuffer) {
		m_bridgeBuffer->clearAllBridges();
	}

	if (m_bibBuffer) {
		m_bibBuffer->clearAllBibs();
	}

	m_showAsVisibleCliff.clear();

	if (m_shroud)
	{	m_shroud->reset();
		m_shroud->setBorderShroudLevel(W3DShroud::defaultBorderShroudLevel());	// half dark at start, see there
	}
}

/**@todo: Ray intersection needs to be optimized with some sort of grid-tracing
(ala line drawing).  We should also try making the search in a front->back order
relative to the ray so we can early exit as soon as we have a hit.
*
//=============================================================================
// BaseHeightMapRenderObjClass::Cast_Ray
//=============================================================================
/** Return intersection of a ray with the heightmap mesh.
This is a quick version that just checks every polygon inside
a 2D bounding rectangle of the ray projected onto the heightfield plane.
For most of our view-picking cases the ray in almost perpendicular to the
map plane so this is very quick (small bounding box).  But it can become slow
for arbitrary rays such as those used in AI visbility checks.(2 units on
opposite corners of the map would check every polygon in the map).
*/
//=============================================================================
bool BaseHeightMapRenderObjClass::Cast_Ray(RayCollisionTestClass & raytest)
{
	TriClass tri;
	Bool hit = false;
	Int X,Y;
	Vector3 normal,P0,P1,P2,P3;
	Bool hasP0 = false;
	Bool hasP1 = false;

	if (!m_map)
		return false;	//need valid pointer to heightmap samples
//HeightSampleType *pData = m_map->getDataPtr();
	//Clip ray to extents of heightfield
	AABoxClass hbox;
	LineSegClass lineseg,lineseg2;
	CastResultStruct	result;
	Int StartCellX = 0;
	Int EndCellX = 0;
 	Int StartCellY = 0;
	Int EndCellY = 0;
	const Int overhang = 2*32+m_map->getBorderSizeInline(); // Allow picking past the edge for scrolling & objects.
 	Vector3 minPt(MAP_XY_FACTOR*(-overhang), MAP_XY_FACTOR*(-overhang), -MAP_XY_FACTOR);
	Vector3 maxPt(MAP_XY_FACTOR*(m_map->getXExtent()+overhang), 
		MAP_XY_FACTOR*(m_map->getYExtent()+overhang), MAP_HEIGHT_SCALE*m_map->getMaxHeightValue()+MAP_XY_FACTOR);
	MinMaxAABoxClass mmbox(minPt, maxPt);
	hbox.Init(mmbox);

	lineseg=raytest.Ray;

	//Set initial ray endpoints
	P0 = raytest.Ray.Get_P0();
	P1 = raytest.Ray.Get_P1();
	result.ComputeContactPoint=true;

	Int p;
	for (p=0; p<3; p++) {
		//find intersection point of ray and terrain bounding box
		result.Reset();
		result.ComputeContactPoint=true;
		Bool newP0 = false;
		Bool newP1 = false;

		if (CollisionMath::Collide(lineseg,hbox,&result))
		{	//ray intersects terrain or starts inside the terrain.
			// StartBad means the ray already begins inside the box, so there is nothing to clip and
			// P0 stands as it is.  Treating it as a failure left hasP0 false and threw the whole cast
			// away, which is what a camera zoomed below the box ceiling did to every ground click.
			hasP0 = true;
			if (!result.StartBad)	//check if start point inside terrain
			{
				newP0 = P0 != result.ContactPoint;
				P0 = result.ContactPoint;			//make intersection point the new start of the ray.
			}

			//reverse direction of original ray and clip again to extent of
			//heightmap
			result.Fraction=1.0f;	//reset the result
			result.StartBad=false;
			lineseg2.Set(lineseg.Get_P1(),lineseg.Get_P0());	//reverse line segment
			if (CollisionMath::Collide(lineseg2,hbox,&result))
			{	hasP1 = true;
				if (!result.StartBad)	//check if end point inside terrain
				{
					newP1 = P1 != result.ContactPoint;
					P1 = result.ContactPoint;	//make intersection point the new end pont of ray
				}
			}
		}

		// The ray never reached the box, so there is no cell range to search.
		if (!hasP0 || !hasP1)
			break;

		// Take the 2D bounding box of ray and check heights
		// inside this box for intersection.
		if (P0.X > P1.X) {	//flip start/end points
			StartCellX = REAL_TO_INT_FLOOR(P1.X/MAP_XY_FACTOR);
			EndCellX = REAL_TO_INT_CEIL(P0.X/MAP_XY_FACTOR);
		}	else {
			StartCellX = REAL_TO_INT_FLOOR(P0.X/MAP_XY_FACTOR);
			EndCellX = REAL_TO_INT_CEIL(P1.X/MAP_XY_FACTOR);
		}
		if (P0.Y > P1.Y) {	//flip start/end points
			StartCellY = REAL_TO_INT_FLOOR(P1.Y/MAP_XY_FACTOR);
			EndCellY = REAL_TO_INT_CEIL(P0.Y/MAP_XY_FACTOR);
		}	else {
			StartCellY = REAL_TO_INT_FLOOR(P0.Y/MAP_XY_FACTOR);
			EndCellY = REAL_TO_INT_CEIL(P1.Y/MAP_XY_FACTOR);
		}

		Int i, j, minHt, maxHt;

		minHt = m_map->getMaxHeightValue();
		maxHt = 0;

		for (j=StartCellY; j<=EndCellY; j++) {
			for (i=StartCellX; i<=EndCellX; i++) {
				Short cur = getClipHeight(i+m_map->getBorderSizeInline(),j+m_map->getBorderSizeInline());
				if (cur<minHt) minHt = cur;
				if (maxHt<cur) maxHt = cur;
			}
		}
		Vector3 minPt(MAP_XY_FACTOR*(StartCellX-1), MAP_XY_FACTOR*(StartCellY-1), MAP_HEIGHT_SCALE*(minHt-1));
		Vector3 maxPt(MAP_XY_FACTOR*(EndCellX+1), MAP_XY_FACTOR*(EndCellY+1), MAP_HEIGHT_SCALE*(maxHt+1));
		MinMaxAABoxClass mmbox(minPt, maxPt);
		hbox.Init(mmbox);

		// Narrowing has stopped moving the ends, so another pass would search the same box.  The
		// cell range above is computed first either way, so an end that needed no clipping still
		// leaves a range behind instead of the previous pass's.
		if (!newP0 && !newP1)
			break;
	}

	// Neither end was ever placed on the terrain box, so there is nothing to search.
	if (!hasP0 || !hasP1)
		return false;

	raytest.Result->ComputeContactPoint=true;	//tell CollisionMath that we need point.

	// Adjust indexes into the bordered height map.

	StartCellX += m_map->getBorderSizeInline();
	EndCellX += m_map->getBorderSizeInline();
	StartCellY += m_map->getBorderSizeInline();
	EndCellY += m_map->getBorderSizeInline();

	Int offset;
	for (offset = 1; offset < 5; offset *= 3) {
		for (Y=StartCellY-offset; Y<=EndCellY+offset; Y++) { 

			for (X=StartCellX-offset; X<=EndCellX+offset; X++) {
				if (m_subdivided && X >= 0 && Y >= 0 && X < m_map->getXExtent()-1 && Y < m_map->getYExtent()-1) {
					// The ground as the subdivided tiles draw it: four quads a cell on the half cell
					// heights, each cut along the cell's own diagonal, wound as the two below are.
					const Bool flip = drawnFlip(X, Y);
					Vector3 grid[9];
					for (Int b = 0; b < 3; b++) {
						for (Int a = 0; a < 3; a++) {
							grid[b*3+a].Set(ADJUST_FROM_INDEX_TO_REAL(X) + a*0.5f*MAP_XY_FACTOR,
								ADJUST_FROM_INDEX_TO_REAL(Y) + b*0.5f*MAP_XY_FACTOR, drawnHalfZ(2*X+a, 2*Y+b));
						}
					}
					for (Int q = 0; q < 4; q++) {
						Vector3 *tl = &grid[(q>>1)*3 + (q&1)];
						Vector3 *tr = tl + 1, *bl = tl + 3, *br = tl + 4;
						Vector3 *corners[2][3] = { { tl, br, bl }, { tl, tr, br } };
						if (flip) {
							corners[0][0] = tr; corners[0][1] = bl; corners[0][2] = tl;
							corners[1][0] = tr; corners[1][1] = br; corners[1][2] = bl;
						}
						for (Int t = 0; t < 2; t++) {
							tri.V[0] = corners[t][0];
							tri.V[1] = corners[t][1];
							tri.V[2] = corners[t][2];
							tri.N = &normal;
							tri.Compute_Normal();
							// every triangle is asked, as Collide keeps the nearest: a nearer one may come later
							if (CollisionMath::Collide(raytest.Ray, tri, raytest.Result))
								hit = true;
							if (raytest.Result->StartBad)
								return true;
						}
					}
					if (hit)
						raytest.Result->SurfaceType = SURFACE_TYPE_DEFAULT;
					continue;
				}
				//test the 2 triangles in this cell
				//	3-----2
				//  |    /|
				//  |  /  |
				//	|/    |
				//  0-----1

				//bottom triangle first
				P0.X=ADJUST_FROM_INDEX_TO_REAL(X);
				P0.Y=ADJUST_FROM_INDEX_TO_REAL(Y);
				P0.Z=MAP_HEIGHT_SCALE*(float)getClipHeight(X, Y);

				P1.X=ADJUST_FROM_INDEX_TO_REAL(X+1);
				P1.Y=ADJUST_FROM_INDEX_TO_REAL(Y);
				P1.Z=MAP_HEIGHT_SCALE*(float)getClipHeight(X+1, Y);

				P2.X=ADJUST_FROM_INDEX_TO_REAL(X+1);
				P2.Y=ADJUST_FROM_INDEX_TO_REAL(Y+1);
				P2.Z=MAP_HEIGHT_SCALE*(float)getClipHeight(X+1, Y+1);

				P3.X=ADJUST_FROM_INDEX_TO_REAL(X);
				P3.Y=ADJUST_FROM_INDEX_TO_REAL(Y+1);
				P3.Z=MAP_HEIGHT_SCALE*(float)getClipHeight(X, Y+1);


				tri.V[0] = &P0; 
				tri.V[1] = &P1;
				tri.V[2] = &P2;
				
				tri.N = &normal;

				tri.Compute_Normal();

				hit = hit || (Bool)CollisionMath::Collide(raytest.Ray, tri, raytest.Result);

				if (raytest.Result->StartBad)
					return true;

				//top triangle
				tri.V[0] = &P2; 
				tri.V[1] = &P3;
				tri.V[2] = &P0;
				
				tri.N = &normal;

				tri.Compute_Normal();

				hit = hit || (Bool)CollisionMath::Collide(raytest.Ray, tri, raytest.Result);

				if (hit)
					raytest.Result->SurfaceType = SURFACE_TYPE_DEFAULT;	///@todo: WW3D uses this to return dirt, grass, etc.  Do we need this?
			}
			// Don't break.  It is possible to intersect 2 triangles, and the second is closer. if (hit) break;
		}
		// Don't break.  It is possible to intersect 2 triangles, and the second is closer. if (hit) break;
	}
	return hit;
}

//=============================================================================
// BaseHeightMapRenderObjClass::getHeightMapHeight
//=============================================================================
/** return the height and normal of the triangle plane containing given location within heightmap. */
//=============================================================================
Real BaseHeightMapRenderObjClass::getHeightMapHeight(Real x, Real y, Coord3D* normal) const
{
  
  // SORRY, KIDS
  // Had to make this function logic safe, so,
  // even though this is a renderObject, and is thus classified as client-side
  // it is responsible for reporting height map heights (for reasons I can't say)
  // but to do so safely, I a going to pass it the logical heighmap from the W3dTerrainVisual
  // yes another nosequiter. Ugh!

  // M Lorenzen

  // LOGIC-THREAD.md phase 3, step 3b: logic's heights are their own copy now (LogicHeightMapData), the
  // same bytes as the visual's logical map whenever no tick is running
	WorldHeightMapData *logicHeights = logicHeightsOrNull();
	return TerrainHeightSampling::getHeightMapHeight(logicHeights, logicHeights, x, y, normal);
}

//=============================================================================
/** getHeightMapHeight for the render: the same sampling over the drawn map, which the tick does not
	write (LogicHeightMapData). */
//=============================================================================
Real BaseHeightMapRenderObjClass::getDrawHeight(Real x, Real y, Coord3D* normal) const
{
	return TerrainHeightSampling::getHeightMapHeight(m_map, m_map, x, y, normal);
}

//=============================================================================
/** The drawn ground at a half cell, the tiles' own height there (TerrainSubdivide::height with the
	cell's flip bit, which is what the tiles cut the cell by). */
//=============================================================================
Real BaseHeightMapRenderObjClass::drawnHalfZ(Int x2, Int y2)
{
	if (m_drawnHalfMap != NULL && m_drawnHalfMap == m_map && x2 >= 0 && y2 >= 0
			&& x2 < m_drawnHalfWidth && y2 < m_drawnHalfHeight)
		return m_drawnHalf[(size_t)y2*m_drawnHalfWidth + x2];
	return computeDrawnHalfZ(x2, y2);
}

Real BaseHeightMapRenderObjClass::computeDrawnHalfZ(Int x2, Int y2)
{
	if (m_map == NULL)
		return 0.0f;
	const TerrainSubdivide::Heights heights = { m_map->getDataPtr(), m_map->getXExtent(), m_map->getYExtent(), m_cliffWalls->isUp() != FALSE };
	const Bool flip = (x2 & y2 & 1) ? drawnFlip(x2 >> 1, y2 >> 1) : FALSE;
	return MAP_HEIGHT_SCALE * TerrainSubdivide::height(heights, x2, y2, flip != FALSE);
}

//=============================================================================
/** A cell's diagonal as the drawn ground cuts it: m_drawnFlip, which updateBlock keeps in both
	shapes.  The map's flip bits only where nothing is kept (the lower terrain detail). */
//=============================================================================
Bool BaseHeightMapRenderObjClass::drawnFlip(Int x, Int y)
{
	if (m_map == NULL)
		return FALSE;
	if (m_drawnFlipWidth > 0 && x >= 0 && y >= 0 && x < m_drawnFlipWidth) {
		const size_t at = (size_t)y*m_drawnFlipWidth + x;
		if (at < m_drawnFlip.size())
			return m_drawnFlip[at] != 0;
	}
	return m_map->getFlipState(x, y);
}

//=============================================================================
/** The tiles' flips (getAlphaUVData's, or a rock wall's own) and the samples of cells x0..x1 by y0..y1,
	whole map indices, inclusive.  TRUE when anything differs from what was kept. */
//=============================================================================
Bool BaseHeightMapRenderObjClass::takeDrawnInputs(Int x0, Int y0, Int x1, Int y1)
{
	if (m_map == NULL)
		return FALSE;
	const Int width = m_map->getXExtent(), height = m_map->getYExtent();
	Bool moved = FALSE;
	if (m_drawnFlipWidth != width - 1 || m_drawnFlip.size() != (size_t)(width - 1)*(height - 1)
			|| m_drawnHeights.size() != (size_t)width*height) {
		m_drawnFlipWidth = width - 1;
		m_drawnFlip.assign((size_t)(width - 1)*(height - 1), 0);
		m_drawnHeights.assign((size_t)width*height, 0);
		x0 = y0 = 0;
		x1 = width - 2;
		y1 = height - 2;
		moved = TRUE;
	}
	x0 = max(x0, 0);
	y0 = max(y0, 0);
	x1 = min(x1, width - 2);
	y1 = min(y1, height - 2);
	const UnsignedByte *data = m_map->getDataPtr();
	const TerrainSubdivide::Heights heights = { data, width, height, m_cliffWalls->isUp() != FALSE };
	for (Int y = y0; y <= y1 + 1; y++) {
		for (Int x = x0; x <= x1 + 1; x++) {
			const size_t at = (size_t)y*width + x;
			if (m_drawnHeights[at] != data[at]) {
				m_drawnHeights[at] = data[at];
				m_cliffWalls->heightMoved(x, y);
				moved = TRUE;
			}
		}
	}
	for (Int y = y0; y <= y1; y++) {
		for (Int x = x0; x <= x1; x++) {
			float U[4], V[4];
			UnsignedByte alpha[4];
			Bool flip = FALSE;
			m_map->getAlphaUVData(x - m_map->getDrawOrgX(), y - m_map->getDrawOrgY(), U, V, alpha, &flip, false);
			const UnsignedByte value = TerrainSubdivide::drawnFlip(heights, x, y, flip != FALSE) ? 1 : 0;
			UnsignedByte &kept = m_drawnFlip[(size_t)y*m_drawnFlipWidth + x];
			if (kept != value) {
				kept = value;
				moved = TRUE;
			}
		}
	}
	if (moved)
		m_drawnRevision++;	// drawnFlip answers differently, whole cells or subdivided
	return moved;
}

//=============================================================================
/** The table drawnHalfZ reads, for the half cells of cells x0..x1 by y0..y1 and their edges.  A map
	of another size, or another map, fills the whole of it. */
//=============================================================================
void BaseHeightMapRenderObjClass::refreshDrawnHalf(Int x0, Int y0, Int x1, Int y1)
{
	if (m_map == NULL)
		return;
	const Int width = 2*m_map->getXExtent() - 1;
	const Int height = 2*m_map->getYExtent() - 1;
	if (m_drawnHalfMap != m_map || width != m_drawnHalfWidth || height != m_drawnHalfHeight) {
		m_drawnHalfMap = NULL;	// read through computeDrawnHalfZ while it fills
		m_drawnHalf.assign((size_t)width*height, 0.0f);
		m_drawnHalfWidth = width;
		m_drawnHalfHeight = height;
		x0 = y0 = 0;
		x1 = m_map->getXExtent();
		y1 = m_map->getYExtent();
	} else {
		m_drawnHalfMap = NULL;
	}
	// computeDrawnHalfZ's answers, each cell's limit worked out once (test_terrain_subdivide holds the two equal)
	struct DrawnFlip
	{
		BaseHeightMapRenderObjClass *ground;
		bool operator()(Int x, Int y) const { return ground->drawnFlip(x, y) != FALSE; }
	} flip = { this };
	const TerrainSubdivide::Heights heights = { m_map->getDataPtr(), m_map->getXExtent(), m_map->getYExtent(), m_cliffWalls->isUp() != FALSE };
	TerrainSubdivide::fill(heights, x0, y0, x1, y1, flip, MAP_HEIGHT_SCALE, &m_drawnHalf[0], width);
	m_drawnHalfMap = m_map;
	m_drawnRevision++;
}

void BaseHeightMapRenderObjClass::freeDrawnHalf(void)
{
	m_drawnRevision++;
	std::vector<Real>().swap(m_drawnHalf);
	std::vector<UnsignedByte>().swap(m_drawnFlip);
	std::vector<UnsignedByte>().swap(m_drawnHeights);
	m_drawnFlipWidth = 0;
	m_drawnHalfMap = NULL;
	m_drawnHalfWidth = 0;
	m_drawnHalfHeight = 0;
}

//=============================================================================
/** The drawn ground at any point: the tiles' own triangles, subdivided or whole cells, each cut on
	the diagonal the tiles take (drawnFlip).  getDrawHeight's plane always cuts 0 to 2, so on a
	flipped cell (a cliff, mostly) half of it lay under the drawn ground.  For what is laid on the
	ground point by point (the attack circle's wash, the order rings, the build grid). */
//=============================================================================
Real BaseHeightMapRenderObjClass::getDrawnHeight(Real x, Real y)
{
	if (m_map == NULL)
		return getDrawHeight(x, y);
	// the tiles' corners: the half cells subdivided, else the samples
	const Int per = m_subdivided ? 2 : 1;
	const Real step = MAP_XY_FACTOR / per;
	const Real fx = x / step + per*m_map->getBorderSizeInline();
	const Real fy = y / step + per*m_map->getBorderSizeInline();
	const Int x2 = REAL_TO_INT_FLOOR(fx);
	const Int y2 = REAL_TO_INT_FLOOR(fy);
	if (x2 < 0 || y2 < 0 || x2 >= per*(m_map->getXExtent()-1) || y2 >= per*(m_map->getYExtent()-1))
		return getDrawHeight(x, y);
	const Real s = fx - x2, t = fy - y2;
	Real z00, z10, z11, z01;
	if (m_subdivided) {
		z00 = drawnHalfZ(x2, y2);
		z10 = drawnHalfZ(x2+1, y2);
		z11 = drawnHalfZ(x2+1, y2+1);
		z01 = drawnHalfZ(x2, y2+1);
	} else {
		const UnsignedByte *data = m_map->getDataPtr();
		const size_t at = (size_t)y2*m_map->getXExtent() + x2;
		const size_t up = at + m_map->getXExtent();
		z00 = MAP_HEIGHT_SCALE*data[at];
		z10 = MAP_HEIGHT_SCALE*data[at + 1];
		z11 = MAP_HEIGHT_SCALE*data[up + 1];
		z01 = MAP_HEIGHT_SCALE*data[up];
	}
	// the quad's cut is its cell's diagonal
	if (!drawnFlip(x2 / per, y2 / per)) {
		if (s >= t)
			return z00 + s*(z10 - z00) + t*(z11 - z10);
		return z00 + t*(z01 - z00) + s*(z11 - z01);
	}
	if (s + t <= 1.0f)
		return z00 + s*(z10 - z00) + t*(z01 - z00);
	return z11 + (1.0f - s)*(z01 - z11) + (1.0f - t)*(z10 - z11);
}

//=============================================================================
Bool BaseHeightMapRenderObjClass::isClearLineOfSight(const Coord3D& pos, const Coord3D& posOther) const
{
	WorldHeightMapData *logicHeights = logicHeightsOrNull();
	return TerrainHeightSampling::isClearLineOfSight(logicHeights, logicHeights, getMaxHeight(), pos, posOther);
}

//=============================================================================
// BaseHeightMapRenderObjClass::getMaxCellHeight
//=============================================================================
/** Returns maximum height of the 4 corners containing the given point */
//=============================================================================
Real BaseHeightMapRenderObjClass::getMaxCellHeight(Real x, Real y) const
{
	WorldHeightMapData *logicHeights = logicHeightsOrNull();
	return TerrainHeightSampling::getMaxCellHeight(logicHeights, logicHeights, x, y);
}

//=============================================================================
// BaseHeightMapRenderObjClass::isCliffCell
//=============================================================================
/** Returns true if the cell containing the point is a cliff cell */
//=============================================================================
Bool BaseHeightMapRenderObjClass::isCliffCell(Real x, Real y)
{
	WorldHeightMap *logicHeightMap = TheTerrainVisual?TheTerrainVisual->getLogicHeightMap():m_map;
	return TerrainHeightSampling::isCliffCell(m_map, logicHeightMap, x, y);
}

//=============================================================================
//=============================================================================
Bool BaseHeightMapRenderObjClass::showAsVisibleCliff(Int xIndex, Int yIndex) const
{
	if (m_map == NULL)
	{	
		return false;
	}

	Int xSize = m_map->getXExtent();

	return m_showAsVisibleCliff[xIndex + yIndex * xSize];
}

//=============================================================================
//=============================================================================
Bool BaseHeightMapRenderObjClass::evaluateAsVisibleCliff(Int xIndex, Int yIndex, Real valuesGreaterThanRad)
{
	// This one never changes, so don't bother recomputing it.
	static const Real distance[4] = 
	{
		0.0f,
		1.0 * MAP_XY_FACTOR,
		sqrt(2.0f) * MAP_XY_FACTOR,
		1.0 * MAP_XY_FACTOR,
	};

	// Note: getHeight will protect us from going out of bounds by returning 0 if we give it
	// a value outside of its bounds.
	UnsignedByte bytes[4] = 
	{ 
		m_map->getHeight(xIndex + 0, yIndex + 0), 
		m_map->getHeight(xIndex + 1, yIndex + 0), 
		m_map->getHeight(xIndex + 1, yIndex + 1), 
		m_map->getHeight(xIndex + 0, yIndex + 1),
	};

	Real heights[4] = 
	{
		INT_TO_REAL(bytes[0]) * MAP_HEIGHT_SCALE,
		INT_TO_REAL(bytes[1]) * MAP_HEIGHT_SCALE,
		INT_TO_REAL(bytes[2]) * MAP_HEIGHT_SCALE,
		INT_TO_REAL(bytes[3]) * MAP_HEIGHT_SCALE,
	};

	Bool anyImpassable = FALSE;	

	for (Int i = 1; i < 4 && !anyImpassable; ++i) {
		if (fabs((heights[i] - heights[0]) / distance[i]) > valuesGreaterThanRad) {
			anyImpassable = TRUE;
		}
	}

	return anyImpassable;
}

//=============================================================================
// BaseHeightMapRenderObjClass::oversizeTerrain
//=============================================================================
/** Sets the terrain oversize amount. */
//=============================================================================
void BaseHeightMapRenderObjClass::oversizeTerrain(Int tilesToOversize) 
{
	// Not needed with flat version. [3/20/2003]
}



//=============================================================================
// BaseHeightMapRenderObjClass::Get_Obj_Space_Bounding_Sphere
//=============================================================================
/** WW3D method that returns object bounding sphere used in frustum culling*/
//=============================================================================
void BaseHeightMapRenderObjClass::Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const
{
	Int x = 0; Int y = 0;
	if (m_map) {
		x = m_map->getXExtent();
		y = m_map->getYExtent();
	}
	Vector3	ObjSpaceCenter((float)x*0.5f*MAP_XY_FACTOR,(float)y*0.5f*MAP_XY_FACTOR,(float)m_minHeight+(m_maxHeight-m_minHeight)*0.5f);
	float length = ObjSpaceCenter.Length();
	
	if (m_map) {
		ObjSpaceCenter.X += m_map->getDrawOrgX()*MAP_XY_FACTOR;
		ObjSpaceCenter.Y += m_map->getDrawOrgY()*MAP_XY_FACTOR;
	}
	sphere.Init(ObjSpaceCenter, length);
}

//=============================================================================
// BaseHeightMapRenderObjClass::Get_Obj_Space_Bounding_Box
//=============================================================================
/** WW3D method that returns object bounding box used in collision detection*/
//=============================================================================
void BaseHeightMapRenderObjClass::Get_Obj_Space_Bounding_Box(AABoxClass & box) const
{
	Int x = 0; Int y = 0;
	if (m_map) {
		x = m_map->getXExtent();
		y = m_map->getYExtent();
	}
	Vector3	minPt(0,0,m_minHeight);
	Vector3	maxPt((float)x*MAP_XY_FACTOR,(float)y*MAP_XY_FACTOR,(float)m_maxHeight);
	MinMaxAABoxClass minMaxBox(minPt, maxPt);

	box.Init(minMaxBox);
}

//-------------------------------------------------------------------------------------------------
/** Get the 3D extent of the terrain visible through the camera.  Return value
	is false if no part of terrain is visible.  This function returns a worse
	case bounding volume based on lowest/highest points in entire terrain.  It
	does not optimize the volume to heights actually visible.  Unlike some of
	the other methods, this function is guaranteed not to miss any visible
	polygons.  The ignoreMaxHeight flag is used to return a box that uses the
	camera position as the maximum height instead of the terrain - good for getting
	a volume enclosing things that can float above terrain.
 */
//-------------------------------------------------------------------------------------------------
/** TerrainLogic::getExtent is the playable map from 0,0; the terrain draws every cell of the
		heightmap, the border ring around it too, and that is what the freecam can see. */
void BaseHeightMapRenderObjClass::getDrawnExtent(Region3D *extent)
{
	const Int border = m_map->getBorderSizeInline();
	extent->lo.set( -border * MAP_XY_FACTOR, -border * MAP_XY_FACTOR, m_minHeight );
	extent->hi.set( (m_map->getXExtent() - 1 - border) * MAP_XY_FACTOR,
		(m_map->getYExtent() - 1 - border) * MAP_XY_FACTOR, m_maxHeight );
}

Bool BaseHeightMapRenderObjClass::getMaximumVisibleBox(const FrustumClass &frustum, AABoxClass *box, Bool ignoreMaxHeight)
{
	//create a plane from the lowest point on the terrain
	PlaneClass	groundPlane(Vector3(0,0,1), m_minHeight);

	//clip each side of the view frustum to ground plane
	float clipFraction;
	Vector3 ClippedCorners[8];
	ClippedCorners[0]=frustum.Corners[0];
	for (Int i=0; i<4; i++)
	{	ClippedCorners[i]=frustum.Corners[i];
		if (groundPlane.Compute_Intersection(frustum.Corners[i],frustum.Corners[i+4],&clipFraction))
		{	//edge intersects the terrain
			ClippedCorners[i+4]=frustum.Corners[i]+(frustum.Corners[i+4]-frustum.Corners[i])*clipFraction;
		}
		else
			ClippedCorners[i+4]=frustum.Corners[i+4];
	}

	if (box)
		box->Init(ClippedCorners,8);

	return TRUE;
}

//=============================================================================
// BaseHeightMapRenderObjClass::Class_ID
//=============================================================================
/** returns the class id, so the scene can tell what kind of render object it has. */
//=============================================================================
Int BaseHeightMapRenderObjClass::Class_ID(void) const
{
	return RenderObjClass::CLASSID_TILEMAP;
}

//=============================================================================
// BaseHeightMapRenderObjClass::Clone
//=============================================================================
/** Not used, but required virtual method. */
//=============================================================================
RenderObjClass *	 BaseHeightMapRenderObjClass::Clone(void) const
{
	assert(false);
	return NULL;
}

//=============================================================================
// BaseHeightMapRenderObjClass::loadRoadsAndBridges
//=============================================================================
/** Loads the roads from the map objects. */
//=============================================================================
void BaseHeightMapRenderObjClass::loadRoadsAndBridges(W3DTerrainLogic *pTerrainLogic, Bool saveGame)
{
	// Bridges first and whatever the device says: loading them is what hands each bridge to the
	// terrain logic, and nothing loads them again.  Behind the device test below, a game alt-tabbed
	// out of fullscreen while the map loaded started with no bridges to cross at all, and in a
	// network game with a map the other machines did not have.  Their buffers fill when drawn.
	if (m_bridgeBuffer) {
		m_bridgeBuffer->loadBridges(pTerrainLogic, saveGame);
	}

	if (DX8Wrapper::_Get_D3D_Device() && (DX8Wrapper::_Get_D3D_Device()->TestCooperativeLevel()) != D3D_OK)
		return;	//device not ready to render anything

#ifdef DO_ROADS
	if (m_roadBuffer) {
		m_roadBuffer->loadRoads();
	}
#endif
}

// ============================================================================
// BaseHeightMapRenderObjClass::worldBuilderUpdateBridgeTowers
// ============================================================================
/** The worldbuilder has it's own method here to update the visual representation
	* of the bridge towers */
// ============================================================================
void BaseHeightMapRenderObjClass::worldBuilderUpdateBridgeTowers( W3DAssetManager *assetManager,
																															SimpleSceneClass *scene )
{

	if( m_bridgeBuffer )
		m_bridgeBuffer->worldBuilderUpdateBridgeTowers( assetManager, scene );

}

void BaseHeightMapRenderObjClass::setShoreLineDetail(void)
{
	if (!m_map)
		return;

	Int m_mapDX=m_map->getXExtent();
	Int m_mapDY=m_map->getYExtent();

	//Find all shoreline tiles so they can get extra alpha blend
	updateShorelineTiles(0,0,m_mapDX-1,m_mapDY-1,m_map);
}

/** This is an extra pre-process of shoreline data to make it more efficient for runtime culling.  It is not
used by the world builder since it modifies the terrain too frequently.  The function also assumes that updateShoreLineTiles()
was previously called and inserted the tiles in the correctly sorted order.
WARNING!!! Current version assumes we always sort the entire map!  So don't set parameters to partial updates! */
void BaseHeightMapRenderObjClass::recordShoreLineSortInfos(void)
{
	if (TheGlobalData->m_isWorldBuilder || !m_shoreLineTilePositions || !m_map)
		return;	//we must be in the builder so don't sort.

	//Find how many sortinfos we need.
	Int shoreLineSortInfosSize = m_map->getXExtent()-1;
	Bool shoreLineSortInfosXMajor=TRUE;

	if (shoreLineSortInfosSize <= (m_map->getYExtent()-1))
	{	shoreLineSortInfosSize = m_map->getYExtent()-1;
		shoreLineSortInfosXMajor=FALSE;
	}

	m_shoreLineSortInfosXMajor= shoreLineSortInfosXMajor;

	//Check if we need to allocate memory
	if (!m_shoreLineSortInfos || shoreLineSortInfosSize > m_shoreLineSortInfosSize)
	{	
		if (m_shoreLineSortInfos)
			delete [] m_shoreLineSortInfos;	//old buffer was too small.

		//Find the major map axis (having the most tiles).
		m_shoreLineSortInfosSize = shoreLineSortInfosSize;

		m_shoreLineSortInfos = NEW shoreLineTileSortInfo[m_shoreLineSortInfosSize];
	}

	//Clear the sort infos
	memset(m_shoreLineSortInfos,0,sizeof(shoreLineTileSortInfo)*m_shoreLineSortInfosSize);

	if (m_shoreLineSortInfosXMajor)	//map is wider than taller, so tiles are already sorted by x
	{
		//scan all the tiles and record batches of tiles using same x value.
		m_shoreLineTileSortMaxCoordinate=m_shoreLineTileSortMinCoordinate=(m_shoreLineTilePositions[0].m_xy & 0xffff);
		for (Int i=0; i<m_numShoreLineTiles; i++)
		{
			Int x=(m_shoreLineTilePositions[i].m_xy & 0xffff);
		
			shoreLineTileSortInfo *sortInfo=&m_shoreLineSortInfos[x];

			if (x > m_shoreLineTileSortMaxCoordinate)
				m_shoreLineTileSortMaxCoordinate=x;

			//find number of tiles in a row using same y coordinate.
			Int j=i+1;
			Int minY,maxY;
			minY=maxY=m_shoreLineTilePositions[i].m_xy >> 16;

			while ((m_shoreLineTilePositions[j].m_xy & 0xffff) == x && j < m_numShoreLineTiles)
			{	//keep track of highest y coordinate.
				Int y = m_shoreLineTilePositions[j].m_xy >> 16;
				if (y > maxY)
					maxY=y;
				j++;
			}

			sortInfo->tileStartIndex=i;
			sortInfo->numTiles=j-i;
			sortInfo->minTileCoordinate=minY;
			sortInfo->maxTileCoordinate=maxY;
			i += sortInfo->numTiles-1;	//skip tiles we just scanned.
		}
	}
	else	//map is taller than wider so tiles are already sorted by y
	{
		//scan all the tiles and record batches of tiles using same y value.
		m_shoreLineTileSortMaxCoordinate=m_shoreLineTileSortMinCoordinate=(m_shoreLineTilePositions[0].m_xy >> 16);
		for (Int i=0; i<m_numShoreLineTiles; i++)
		{
			Int y=(m_shoreLineTilePositions[i].m_xy >> 16);
		
			shoreLineTileSortInfo *sortInfo=&m_shoreLineSortInfos[y];

			if (y > m_shoreLineTileSortMaxCoordinate)
				m_shoreLineTileSortMaxCoordinate=y;

			//find number of tiles in a row using same y coordinate.
			Int j=i+1;
			Int minX,maxX;
			minX=maxX=m_shoreLineTilePositions[i].m_xy & 0xffff;

			while ((m_shoreLineTilePositions[j].m_xy >> 16) == y && j < m_numShoreLineTiles)
			{	//keep track of highest x coordinate.
				Int x = m_shoreLineTilePositions[j].m_xy & 0xffff;
				if (x > maxX)
					maxX=x;
				j++;
			}

			sortInfo->tileStartIndex=i;
			sortInfo->numTiles=j-i;
			sortInfo->minTileCoordinate=minX;
			sortInfo->maxTileCoordinate=maxX;
			i += sortInfo->numTiles-1;	//skip tiles we just scanned.
		}
	}
}

void BaseHeightMapRenderObjClass::updateShorelineTile(Int i, Int j, Int border, WorldHeightMap *pMap)
{
	Int waterSide;
	Real waterZ0,waterZ1,waterZ2,waterZ3;
	Real terrainZ0, terrainZ1, terrainZ2, terrainZ3;

	//Figure out maximum depth of water before we reach the m_minWaterOpacity value.  Depths greater than this don't need
	//custom shoreline tiles because they will get their opacity from the default value stored in the frame buffer during
	//a screen clear operation.
	Real transparentDepth=TheWaterTransparency->m_transparentWaterDepth*TheWaterTransparency->m_minWaterOpacity;
	Real depthScaleFactor = 1.0f/transparentDepth;

	Real X0=(i-border)*MAP_XY_FACTOR;
	Real Y0=(j-border)*MAP_XY_FACTOR;
	waterSide=(waterZ0=TheWaterRenderObj->getWaterHeight(X0,Y0)) > ((terrainZ0=MAP_HEIGHT_SCALE*pMap->getHeight(i,j)));
	Real X1=(i-border+1)*MAP_XY_FACTOR;
	Real Y1=(j-border+1)*MAP_XY_FACTOR;
	waterSide |=((waterZ1=TheWaterRenderObj->getWaterHeight(X1,Y0)) > ((terrainZ1=MAP_HEIGHT_SCALE*pMap->getHeight(i+1,j)))) << 1;
	waterSide |=((waterZ2=TheWaterRenderObj->getWaterHeight(X1,Y1)) > ((terrainZ2=MAP_HEIGHT_SCALE*pMap->getHeight(i+1,j+1)))) << 2;
	waterSide |=((waterZ3=TheWaterRenderObj->getWaterHeight(X0,Y1)) > ((terrainZ3=MAP_HEIGHT_SCALE*pMap->getHeight(i,j+1)))) << 3;

	if (!waterSide || (waterZ0*waterZ1*waterZ2*waterZ3) <= 0)
		return;	//all verts are on positive (surface) side of water so don't need blending.  Or one of them is outside the water plane bounds (waterHeight <= 0!)

	//Check if mix of under/over water vertices or some vertices within depth fade region.
	if (waterSide < 0xf || (waterZ0 - terrainZ0) < transparentDepth ||
		(waterZ1 - terrainZ1) < transparentDepth || (waterZ2 - terrainZ2) < transparentDepth
		|| (waterZ3 - terrainZ3) < transparentDepth)
	{	//add tile to set that needs shoreline blending.
		if (m_numShoreLineTiles >= m_shoreLineTilePositionsSize)
		{	//no more room to store extra blend tiles so enlarge the buffer.
			shoreLineTileInfo *tempPositions=NEW shoreLineTileInfo[m_shoreLineTilePositionsSize+512];
			memcpy(tempPositions, m_shoreLineTilePositions, m_shoreLineTilePositionsSize*sizeof(shoreLineTileInfo));
			delete [] m_shoreLineTilePositions;
			//enlarge by more tiles to reduce memory trashing
			m_shoreLineTilePositions = tempPositions;
			m_shoreLineTilePositionsSize += 512;
		}
		//Pack x and y position into single integer since maps are limited in size
		shoreLineTileInfo *shoreInfo=&m_shoreLineTilePositions[m_numShoreLineTiles];
		shoreInfo->m_xy=i | (j <<16);
		shoreInfo->verts[0]=X0;	shoreInfo->verts[1]=Y0; shoreInfo->verts[2]=terrainZ0;
		shoreInfo->t0=(waterZ0 - terrainZ0)*depthScaleFactor;
		shoreInfo->verts[3]=X1;	shoreInfo->verts[4]=Y0; shoreInfo->verts[5]=terrainZ1;
		shoreInfo->t1=(waterZ1 - terrainZ1)*depthScaleFactor;
		shoreInfo->verts[6]=X1;	shoreInfo->verts[7]=Y1; shoreInfo->verts[8]=terrainZ2;
		shoreInfo->t2=(waterZ2 - terrainZ2)*depthScaleFactor;
		shoreInfo->verts[9]=X0;	shoreInfo->verts[10]=Y1; shoreInfo->verts[11]=terrainZ3;
		shoreInfo->t3=(waterZ3 - terrainZ3)*depthScaleFactor;

		m_numShoreLineTiles++;
	}
}

/**Scan through our map and record all tiles which cross a water plane and are within visible depth under
water.*/
void BaseHeightMapRenderObjClass::updateShorelineTiles(Int minX, Int minY, Int maxX, Int maxY, WorldHeightMap *pMap)
{
	Int border = pMap->getBorderSizeInline();

	//Clamp region to valid terrain tiles
	if (minX<0)
		minX = 0;
	if (minY<0)
		minY = 0;
	if (maxX > (pMap->getXExtent() - 1))
		maxX = (pMap->getXExtent() - 1);
	if (maxY > (pMap->getYExtent() - 1))
		maxY = (pMap->getYExtent() - 1);

	if (!m_shoreLineTilePositions)
	{	//Need to allocate memory
		m_shoreLineTilePositions = NEW shoreLineTileInfo[DEFAULT_MAX_MAP_SHORELINE_TILES];
		m_shoreLineTilePositionsSize = DEFAULT_MAX_MAP_SHORELINE_TILES;
	}
	
	//First remove any existing extra blend tiles within this partial region
	for (Int j=0; j<m_numShoreLineTiles; j++)
	{	Int x = m_shoreLineTilePositions[j].m_xy & 0xffff;
		Int y = m_shoreLineTilePositions[j].m_xy >> 16;
		if (x >= minX && x < maxX &&
			y >= minY && y < maxY)
		{	//this tile is inside region being updated so remove it by shifting tile array
			memmove(m_shoreLineTilePositions+j,m_shoreLineTilePositions+j+1,(m_numShoreLineTiles-1-j)*sizeof(shoreLineTileInfo));
			m_numShoreLineTiles--;
			j--;	//look at current tile again since it was removed.
		}
	}

	if (TheWaterTransparency->m_transparentWaterDepth == 0 || !TheGlobalData->m_showSoftWaterEdge)
		return;

	//we want to add the tiles in a certain order to make culling faster
	//by default they are inserted in x-order
	Bool shoreLineSortInfosXMajor=FALSE;
	if (!TheGlobalData->m_isWorldBuilder)	//we're in the game, not the builder
	{		
		if ((m_map->getXExtent()-1) > (m_map->getYExtent()-1))
			shoreLineSortInfosXMajor=TRUE;
	}

	Int j;	// VC6 leaked the 'j' of an earlier for() out to here
	if (shoreLineSortInfosXMajor)
		for (Int i=minX; i<maxX; i++)
			for (j=minY; j<maxY; j++)
			{
				updateShorelineTile(i,j,border,pMap);
			}
	else
		for (j=minY; j<maxY; j++)
			for (Int i=minX; i<maxX; i++)
			{
				updateShorelineTile(i,j,border,pMap);
			}

	recordShoreLineSortInfos();
}

/** Generate a lookup table for arbitrary angled impassable area viewing. */
void BaseHeightMapRenderObjClass::updateViewImpassableAreas(Bool partial, Int minX, Int maxX, Int minY, Int maxY)
{
	Int xSize = m_map->getXExtent();
	Int ySize = m_map->getYExtent();
	if (m_showAsVisibleCliff.size() != xSize * ySize) {
		m_showAsVisibleCliff.resize(xSize * ySize);
	}

	if (!partial) {
		minX = 0;
		minY = 0;
		maxX = xSize;
		maxY = ySize;
	}

	// save calculating the tangent over and over again.
	Real tanImpassableRad = tan(m_curImpassableSlope / 360.f * 2 * PI);
	for (Int j = minY; j < maxY; ++j) {
		for (Int i = minX; i < maxX; ++i) {
			m_showAsVisibleCliff[i + j * xSize] = evaluateAsVisibleCliff(i, j, tanImpassableRad);
		}
	}
}

/** Generate a lookup table which can be used to generate an
alpha value from a given set of uv coordinates.  Currently used
for smoothing water/terrain border*/
void BaseHeightMapRenderObjClass::initDestAlphaLUT(void)
{
	if (!m_destAlphaTexture)
		return;

	SurfaceClass *surf=m_destAlphaTexture->Get_Surface_Level();

	if (surf)
	{
		Int pitch;
		UnsignedInt *pData=(UnsignedInt*)surf->Lock(&pitch);

		Int maxOpacity=(Int)(TheWaterTransparency->m_minWaterOpacity * 255.0f);
		Int alpha;

		if (pData)
		{
			//Fill texture with alpha gradient
			for (Int x=0; x<256; x++)
			{	
				alpha = x;
				if (alpha > maxOpacity)
					alpha = maxOpacity;
				*pData=(alpha<<24)|0x00ffffff;
				pData++;
			}
			surf->Unlock();
		}

		m_destAlphaTexture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		m_destAlphaTexture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		REF_PTR_RELEASE(surf);
		m_currentMinWaterOpacity = TheWaterTransparency->m_minWaterOpacity;
	}
}

//=============================================================================
// BaseHeightMapRenderObjClass::initHeightData
//=============================================================================
/** Allocate a heightmap of x by y vertices and fill with initial height values.
Also allocates all rendering resources such as vertex buffers, index buffers, 
shaders, and materials.*/
//=============================================================================
Int BaseHeightMapRenderObjClass::initHeightData(Int x, Int y, WorldHeightMap *pMap, RefRenderObjListIterator *pLightsIteratork, Bool updateExtraPassTiles)
{	

	REF_PTR_SET(m_map, pMap);	//update our heightmap pointer in case it changed since last call.
	// a device reset re-inits the same map from inside the overlap window, beside a tick that may be
	// flattening cells the drawn map takes only after it
	if (pMap && !LogicThread::isInsideWindow())
		s_logicHeights.copyFrom(pMap);
	m_staticDiffuseStale = true;
	m_terrainContentVersion++;
	m_drawnRevision++;	// another map, or the same one read again
	m_cliffWalls->forget();
	m_skirtStale = TRUE;
	m_skirtSceneryStale = TRUE;

	if (m_shroud)
		m_shroud->init(m_map,TheGlobalData->m_partitionCellSize,TheGlobalData->m_partitionCellSize);
#ifdef DO_ROADS
	m_roadBuffer->setMap(m_map);
#endif
	HeightSampleType *data = NULL;
	if (pMap) {
		data = pMap->getDataPtr();
	}

	if (m_treeBuffer) {
		Region2D bounds;
		bounds.lo.x = 0;
		bounds.lo.y = 0;
		bounds.hi.x = (pMap->getXExtent() - 2*pMap->getBorderSize()) *MAP_XY_FACTOR;
		bounds.hi.y = (pMap->getYExtent() - 2*pMap->getBorderSize()) *MAP_XY_FACTOR;
		m_treeBuffer->setBounds(bounds);
	}

	if (updateExtraPassTiles)
	{
		m_numShoreLineTiles = 0;
		//Do some preprocessing on map to extract useful data
		if (pMap)
		{
			//Find min/max values for all terrain heights, useful for rendering optimization
			// (the pass is gameengine's, TerrainHeightSampling: isClearLineOfSight stops at m_maxHeight)
			TerrainHeightSampling::findMinMaxHeights(pMap, m_minHeight, m_maxHeight);
			// the pass's first two lines, which the shoreline pass below reads too
			Int m_mapDX=pMap->getXExtent();
			Int m_mapDY=pMap->getYExtent();

			//Find all shoreline tiles so they can get extra alpha blend
			updateShorelineTiles(0,0,m_mapDX-1,m_mapDY-1,pMap);
			if (TheWaterTransparency->m_minWaterOpacity != m_currentMinWaterOpacity)
				initDestAlphaLUT();
		}
	}

	Set_Force_Visible(TRUE);	//terrain is always visible.
	m_needFullUpdate = true;

	m_scorchesInBuffer = 0; 
	m_curNumScorchVertices=0;
	m_curNumScorchIndices=0;
	// If the textures aren't allocated (usually because of a hardware reset) need to allocate.
	Bool needToAllocate = false;
	if (m_stageTwoTexture == NULL) {
		needToAllocate = true;
	}
	if (data && needToAllocate)
	{	//requested heightmap different from old one.
		//allocate a new one.
		freeMapResources();	//free old data and ib/vb
		REF_PTR_SET(m_map,pMap);	//update our heightmap pointer in case it changed since last call.
		m_stageTwoTexture=NEW CloudMapTerrainTextureClass;
		m_stageThreeTexture=NEW LightMapTerrainTextureClass(m_macroTextureName);
		m_destAlphaTexture=MSGNEW("TextureClass") TextureClass(256,1,WW3D_FORMAT_A8R8G8B8,MIP_LEVELS_1);
		initDestAlphaLUT();
#ifdef DO_SCORCH
		allocateScorchBuffers();
#endif

		m_vertexMaterialClass=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);

		m_shaderClass = detailOpaqueShader;	//		ShaderClass::_PresetOpaqueShader;
	}

	return 0;
}

#ifdef DO_SCORCH
//=============================================================================
// BaseHeightMapRenderObjClass::freeScorchBuffers
//=============================================================================
/** Frees the vertex buffers for scorches.*/
//=============================================================================
void BaseHeightMapRenderObjClass::freeScorchBuffers(void)
{
	for (Int b = 0; b < SCORCH_BUFFERS; b++) {
		REF_PTR_RELEASE(m_vertexScorch[b]);
		REF_PTR_RELEASE(m_indexScorch[b]);
		m_scorchVertices[b] = 0;
		m_scorchIndices[b] = 0;
	}
	REF_PTR_RELEASE(m_scorchTexture);
	REF_PTR_RELEASE(m_vertexCrater);
	REF_PTR_RELEASE(m_indexCrater);
	REF_PTR_RELEASE(m_craterTexture);
	m_craterVertices = 0;
	m_craterIndices = 0;
	m_cratersBuilt = FALSE;
}

//=============================================================================
// BaseHeightMapRenderObjClass::allocateScorchBuffers
//=============================================================================
/** Allocates the vertex buffer and texture for scorches.*/
//=============================================================================
void BaseHeightMapRenderObjClass::allocateScorchBuffers(void)
{
	// the first pair; the subdivided ground's others are made the first time a fill reaches them
	m_vertexScorch[0]=NEW_REF(DX8VertexBufferClass,(DX8_FVF_XYZDUV1,MAX_SCORCH_VERTEX,DX8VertexBufferClass::USAGE_DEFAULT));
	m_indexScorch[0]=NEW_REF(DX8IndexBufferClass,(MAX_SCORCH_INDEX));
	m_scorchTexture=NEW ScorchTextureClass;
	applyScorchTextureLOD();	// a fresh texture starts at full size; the player may have asked for less
	m_scorchesInBuffer = 0; // If we just allocated the buffers, we got no scorches in the buffer.
	m_curNumScorchVertices=0;
	m_curNumScorchIndices=0;
#ifdef _DEBUG
	Vector3 loc(4*MAP_XY_FACTOR,4*MAP_XY_FACTOR,0);
	addScorch(loc, 1*MAP_XY_FACTOR, SCORCH_1);
	loc.Y += 10*MAP_XY_FACTOR;
	loc.X += 5*MAP_XY_FACTOR;
	addScorch(loc, 3*MAP_XY_FACTOR, SCORCH_1);
#endif

}

//=============================================================================
// BaseHeightMapRenderObjClass::updateScorches
//=============================================================================
/** Builds the vertex buffer data for drawing the scorches.*/
//=============================================================================
void BaseHeightMapRenderObjClass::updateScorches(void)
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_scorchesPending && (now < m_scorchesBuilt || now - m_scorchesBuilt >= (UnsignedInt)GroundMarks::NEW_MARK_FRAMES)) {
		m_scorchesPending = FALSE;
		m_scorchesInBuffer = 0;
	}
	// Built already.  This read "> 1", so a map with exactly one scorch rebuilt it on every render
	// pass, through two whole-buffer locks: 900 KB copied twice to draw one crater.
	if (m_scorchesInBuffer > 0) {
		return;
	}
	if (m_numScorches==0 && m_groundMarks.empty()) {
		m_curNumScorchVertices = 0;
		m_curNumScorchIndices = 0;
		return;
	}
	if (!m_indexScorch[0] || !m_vertexScorch[0]) {
		return;
	}
	m_scorchesPending = FALSE;	// every scorch on the list goes in now
	m_scorchesBuilt = now;
	m_curNumScorchVertices = 0;
	m_curNumScorchIndices = 0;
	for (Int b = 0; b < SCORCH_BUFFERS; b++) {
		m_scorchVertices[b] = 0;
		m_scorchIndices[b] = 0;
	}
	// A mark on the subdivided ground is four times the indices, so it gets four pairs and keeps EA's count.
	const Int buffersToFill = m_subdivided ? SCORCH_BUFFERS : 1;

	Int curScorch;
	Real shadeR, shadeG, shadeB;
	shadeR = TheGlobalData->m_terrainAmbient[0].red;
	shadeG = TheGlobalData->m_terrainAmbient[0].green;
	shadeB = TheGlobalData->m_terrainAmbient[0].blue;
	shadeR += TheGlobalData->m_terrainDiffuse[0].red/2;
	shadeG += TheGlobalData->m_terrainDiffuse[0].green/2;
	shadeB += TheGlobalData->m_terrainDiffuse[0].blue/2;
	shadeR*=255.0f;
	shadeG*=255.0f;
	shadeB*=255.0f;
	//
	// Ambient plus half the diffuse can be over 1.0 - a map lit brightly is enough - and nothing
	// held these to a byte.  The red channel is shifted up sixteen bits, so anything past 255 ran
	// straight into the alpha byte and the scorch came out the wrong colour and the wrong opacity.
	//
	if (shadeR > 255.0f) shadeR = 255.0f;	if (shadeR < 0.0f) shadeR = 0.0f;
	if (shadeG > 255.0f) shadeG = 255.0f;	if (shadeG < 0.0f) shadeG = 0.0f;
	if (shadeB > 255.0f) shadeB = 255.0f;	if (shadeB < 0.0f) shadeB = 0.0f;
	Int diffuse=REAL_TO_INT(shadeB) | (REAL_TO_INT(shadeG) << 8) | (REAL_TO_INT(shadeR) << 16) | ((int)255 << 24);
	m_scorchesInBuffer = 0;
	// The loop runs over the scorches and, above them, the Battle Marks' slots, which come first, newest
	// first and in at most half the indices, so a long fight leaves the other half to the scorches.  The
	// ring is empty with the option off and this is the old loop.
	const Int markSlots = m_groundMarks.empty() ? 0 : GroundMarks::CAPACITY;
	const UnsignedInt markFrame = TheGameLogic->getFrame();
	const Real MARK_ALPHA = 220.0f;
	curScorch = m_numScorches-1+markSlots;
	for (Int buffer = 0; buffer < buffersToFill && curScorch >= 0; buffer++) {
	if (m_vertexScorch[buffer] == NULL) {
		m_vertexScorch[buffer]=NEW_REF(DX8VertexBufferClass,(DX8_FVF_XYZDUV1,MAX_SCORCH_VERTEX,DX8VertexBufferClass::USAGE_DEFAULT));
		m_indexScorch[buffer]=NEW_REF(DX8IndexBufferClass,(MAX_SCORCH_INDEX));
	}
	DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_indexScorch[buffer]);
	UnsignedShort *ib=lockIdxBuffer.Get_Index_Array();

	DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexScorch[buffer]);
	VertexFormatXYZDUV1 *vb = (VertexFormatXYZDUV1*)lockVtxBuffer.Get_Vertex_Array();

	// a failed lock - a device that has gone away - hands back nothing to write into, and the
	// counts stay at zero so nothing is drawn from a buffer that was never filled; nothing counts as
	// built either, so the next frame tries again (a later pair's lock fails with marks already counted)
	if (ib == NULL || vb == NULL) {
		m_scorchesInBuffer = 0;
		return;
	}

	UnsignedShort *curIb = ib;
	VertexFormatXYZDUV1 *curVb = vb;
	Int &bufferVertices = m_scorchVertices[buffer];
	Int &bufferIndices = m_scorchIndices[buffer];

	for (; curScorch>=0; curScorch--) {
		Real radius;
		Vector3 loc;
		Int type;
		Int vertexDiffuse = diffuse;
		if (curScorch >= m_numScorches) {
			const GroundMarks::Mark &mark = m_groundMarks.newest(m_numScorches + markSlots - 1 - curScorch);
			if (mark.radius <= 0.0f) {
				continue;
			}
			m_scorchesInBuffer++;
			const Real strength = GroundMarks::strength(markFrame - mark.born);
			if (strength <= 0.0f || m_curNumScorchIndices > buffersToFill*MAX_SCORCH_INDEX/2) {
				continue;
			}
			radius = mark.radius;
			loc.Set(mark.x, mark.y, 0.0f);
			type = mark.type;
			vertexDiffuse = (diffuse & 0x00FFFFFF) | (REAL_TO_INT(strength * MARK_ALPHA) << 24);
		} else {
			m_scorchesInBuffer++;
			radius = m_scorches[curScorch].radius;
			loc = m_scorches[curScorch].location;
			type = m_scorches[curScorch].scorchType;
		}
		if (type<0) {
			type = 0;
		}
		if (type >= SCORCH_MARKS_IN_TEXTURE) {
			type = 0;
		}
		// The scorchmarks are spaced out by 1.5 in the texture.
		const Int verticesBefore = bufferVertices;
		const Int indicesBefore = bufferIndices;
		const Int written = writeGroundDisc(curVb, curIb, bufferVertices, bufferIndices, loc, radius,
			(type%SCORCH_PER_ROW) * 1.5f, (type/SCORCH_PER_ROW) * 1.5f, (Real)(SCORCH_PER_ROW+1), vertexDiffuse);
		m_curNumScorchVertices += bufferVertices - verticesBefore;
		m_curNumScorchIndices += bufferIndices - indicesBefore;
		if (written < 0) {
			// A full pair hands the mark on to the next; one too big for an empty pair is passed over.
			if (bufferVertices == 0)
				continue;
			break;
		}
	}
	}	// next pair

}

//=============================================================================
// BaseHeightMapRenderObjClass::writeGroundDisc
//=============================================================================
Int BaseHeightMapRenderObjClass::writeGroundDisc(VertexFormatXYZDUV1 *&curVb, UnsignedShort *&curIb, Int &bufferVertices, Int &bufferIndices,
	const Vector3 &loc, Real radius, Real uOffset, Real vOffset, Real uvDivisor, Int vertexDiffuse)
{
		Real amtToFloat = 0;
		amtToFloat = MAP_HEIGHT_SCALE/10;

		Int minX = REAL_TO_INT_FLOOR((loc.X-radius)/MAP_XY_FACTOR);
		Int minY = REAL_TO_INT_FLOOR((loc.Y-radius)/MAP_XY_FACTOR);
		if (minX<-m_map->getBorderSizeInline()) minX=-m_map->getBorderSizeInline();
		if (minY<-m_map->getBorderSizeInline()) minY=-m_map->getBorderSizeInline();
		Int maxX = REAL_TO_INT_CEIL((loc.X+radius)/MAP_XY_FACTOR);
		Int maxY = REAL_TO_INT_CEIL((loc.Y+radius)/MAP_XY_FACTOR);
		maxX++; maxY++;
		if (maxX > m_map->getXExtent()-m_map->getBorderSizeInline()) {
			maxX = m_map->getXExtent()-m_map->getBorderSizeInline();
		}
		if (maxY > m_map->getYExtent()-m_map->getBorderSizeInline()) {
			maxY = m_map->getYExtent()-m_map->getBorderSizeInline();
		}
		if (maxX-minX <= 0 || maxY-minY <= 0) {
			return 0;
		}
		// The scorch's grid is the ground's: half cells when the tiles are subdivided, so it lies on
		// what they draw (drawnHalfZ) instead of cutting through it.
		const Int step = drawnStep();
		const Int border = m_map->getBorderSizeInline();
		Int vertexCountX = (2*(maxX-minX-1))/step + 1;
		Int vertexCountY = (2*(maxY-minY-1))/step + 1;
		// The whole scorch fits or none of it is written.  Checking inside the loops left the last
		// one half drawn, a strip of triangles cut off wherever the buffer ran out.  Newest first, so
		// what gets dropped when it is full is the oldest marks.
		if (bufferVertices + vertexCountX*vertexCountY > MAX_SCORCH_VERTEX ||
				bufferIndices + 6*(vertexCountX-1)*(vertexCountY-1) > MAX_SCORCH_INDEX) {
			return -1;
		}
		Int startVertex = bufferVertices;
		Int i, j;
		for (j=0; j<vertexCountY; j++) {
			for (i=0; i<vertexCountX; i++) {
				const Int x2 = 2*(minX+border) + i*step;
				const Int y2 = 2*(minY+border) + j*step;
				curVb->diffuse = vertexDiffuse;
				Real theZ;
				theZ = amtToFloat+drawnHalfZ(x2, y2);
				Real X = (x2 - 2*border)*(0.5f*MAP_XY_FACTOR);
				Real Y = (y2 - 2*border)*(0.5f*MAP_XY_FACTOR);
				curVb->u1 = (uOffset + 0.5f + (X - loc.X)/(2*radius)) / uvDivisor;
				curVb->v1 = (vOffset + 0.5f + (Y - loc.Y)/(2*radius)) / uvDivisor;
				curVb->x = X;
				curVb->y = Y;
				curVb->z = theZ;
				curVb++;
				bufferVertices++;
			}
		}
		Int yOffset = vertexCountX;
		for (j=0; j<vertexCountY-1; j++) {
			for (i=0; i<vertexCountX-1; i++) {
				// the quad's cell, whose diagonal it takes as the tiles do
				Int xNdx = (2*(minX+border) + i*step) >> 1;
				Int yNdx = (2*(minY+border) + j*step) >> 1;
				Bool flipForBlend = drawnFlip(xNdx, yNdx);
				const Int tl = startVertex + j*yOffset + i;
				curIb = TerrainSubdivide::quad(curIb, tl, tl+1, tl+1+yOffset, tl+yOffset, flipForBlend != FALSE);
				bufferIndices+=6;
			}
		}
		return 1;
}

#endif

//=============================================================================
// BaseHeightMapRenderObjClass::clearAllScorches
//=============================================================================
/** Removes all scorches. */
//=============================================================================
void BaseHeightMapRenderObjClass::clearAllScorches(void)
{
#ifdef DO_SCORCH
	m_numScorches=0;
	m_numStaticScorches=0;
	m_scorchesInBuffer=0;
	m_scorchesPending=FALSE;
	m_scorchesBuilt=0;
	m_groundMarks.clear();
	m_groundMarksBuilt=0;
	m_groundMarksPending=FALSE;
	m_craters.clear();
	m_cratersBuilt=FALSE;
#endif
}

//=============================================================================
// BaseHeightMapRenderObjClass::groundMarksOn
//=============================================================================
Bool BaseHeightMapRenderObjClass::groundMarksOn(void)
{
	return TheGlobalData->m_groundMarks && !TheGlobalData->m_classicGraphics && RenderEffects::WorldEffectsAvailable();
}

//=============================================================================
// BaseHeightMapRenderObjClass::addGroundMark
//=============================================================================
void BaseHeightMapRenderObjClass::addGroundMark(const Vector3 &location, Real radius, Int type)
{
#ifdef DO_SCORCH
	if (groundMarksOn() && !TheTerrainLogic->isUnderwater(location.X, location.Y)) {
		m_groundMarks.add(location.X, location.Y, radius, type, TheGameLogic->getFrame());
		m_groundMarksPending = TRUE;
	}
#endif
}

//=============================================================================
// BaseHeightMapRenderObjClass::foliageHit
//=============================================================================
void BaseHeightMapRenderObjClass::foliageHit(const Vector3 &location, Real radius, Bool fire)
{
	if (fire) {
		if (m_treeBuffer)
			m_treeBuffer->igniteTrees(location, radius, 0);
		if (m_grassBuffer)
			m_grassBuffer->ignite(location, radius);
		return;
	}
	if (m_treeBuffer)
		m_treeBuffer->blastTrees(location, radius);
	// the grass goes off a little short of where the trees go down: the edge of a blast bends it
	const Real GRASS_BLAST_SHARE = 0.7f;
	if (m_grassBuffer)
		m_grassBuffer->blast(location, GRASS_BLAST_SHARE * radius);
}

Bool BaseHeightMapRenderObjClass::grassLiesDown(void) const
{
	return m_grassBuffer != NULL && m_grassBuffer->liesDown();
}

void BaseHeightMapRenderObjClass::pressGrass(const Vector3 &from, const Vector3 &to, Real halfWidth, Real weight)
{
	if (grassLiesDown())
		m_grassBuffer->press(from, to, halfWidth, weight);
}

//=============================================================================
// BaseHeightMapRenderObjClass::addCrater
//=============================================================================
void BaseHeightMapRenderObjClass::addCrater(const Vector3 &location, Real blastRadius)
{
#ifdef DO_SCORCH
	const Real radius = GroundMarks::craterRadius(blastRadius);
	const Coord3D at = { location.X, location.Y, location.Z };
	if (radius <= 0.0f || !groundMarksOn() || TheTerrainLogic->isUnderwater(location.X, location.Y)
			|| TheTerrainLogic->getHighestLayerForDestination(&at) != LAYER_GROUND) {
		return;	// too small to dig, or it fell in water or on a bridge or a wall
	}
	if (!isInSight(location.X, location.Y)) {
		const UnseenScorch crater = { location, blastRadius, SCORCH_1, TRUE };
		keepUntilSeen(crater);
	} else if (m_craters.add(location.X, location.Y, radius)) {
		m_cratersBuilt = FALSE;
		DEBUG_LOG(("CRATER: frame %d at (%.0f,%.0f) radius %.1f, %d held\n", TheGameLogic->getFrame(),
			location.X, location.Y, radius, m_craters.held()));
	}
#endif
}

#ifdef DO_SCORCH
//=============================================================================
// BaseHeightMapRenderObjClass::updateGroundMarks
//=============================================================================
/** The marks share the scorches' buffers, whose rebuild is two whole-buffer locks, so a new mark does
	* not rebuild them at once (a barrage would, every frame) and a fade moves in steps.  The option
	* turned off, or every mark spent, takes one last rebuild with the ring empty. */
//=============================================================================
void BaseHeightMapRenderObjClass::updateGroundMarks(void)
{
	if (m_groundMarks.empty()) {
		return;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!groundMarksOn() || !m_groundMarks.anyLeft(now)) {
		m_groundMarks.clear();
		m_groundMarksPending = FALSE;
		m_scorchesInBuffer = 0;
		return;
	}
	if (now - m_groundMarksBuilt >= (UnsignedInt)(m_groundMarksPending ? GroundMarks::NEW_MARK_FRAMES : GroundMarks::FADE_STEP_FRAMES)) {
		m_groundMarksPending = FALSE;
		m_groundMarksBuilt = now;
		m_scorchesInBuffer = 0;
	}
}
#endif

//=============================================================================
// BaseHeightMapRenderObjClass::markScorchesStatic
//=============================================================================
/** Everything on the list right now came out of the map file. Say so, so that combat never
	* evicts it. Called once, when the terrain has finished loading the map's own scorch objects. */
//=============================================================================
void BaseHeightMapRenderObjClass::markScorchesStatic(void)
{
#ifdef DO_SCORCH
	m_numStaticScorches = m_numScorches;
#endif
}

//=============================================================================
// BaseHeightMapRenderObjClass::addScorch
//=============================================================================
/** Adds a scorch mark. */
//=============================================================================
void BaseHeightMapRenderObjClass::addScorch(Vector3 location, Real radius, Scorches type)
{
#ifdef DO_SCORCH
	//
	// Ask whether this is a duplicate first.  Making room came before the check, so a full list
	// handed the same crater twice threw away its oldest scorch and then returned without adding
	// anything - a mark on the ground disappeared and nothing took its place.  Two tanks firing at
	// the same spot is all it takes.
	//
	Int i;
	Real limit = radius/4;
	for (i=0; i<m_numScorches; i++) {
		if ( abs(location.X-m_scorches[i].location.X) < limit &&
				 abs(location.Y-m_scorches[i].location.Y) < limit &&
				 abs(radius - m_scorches[i].radius) < limit &&
				 m_scorches[i].scorchType == type) {
			return; // basically a duplicate.
		}
	}

	if (m_numScorches >= MAX_SCORCH_MARKS) {
		// Make room by dropping the oldest scorch the fighting made, not the oldest scorch there is.
		// The front of this list is whatever the map file put down, and shifting from index 0 ate
		// one of those every time the list filled up - so a long match wiped the level designer's
		// craters off the ground one by one.
		if (m_numStaticScorches >= MAX_SCORCH_MARKS)
			return;		// nothing but map scorches: keep them all and drop this one instead

		for (i=m_numStaticScorches; i<MAX_SCORCH_MARKS-1; i++) {
			m_scorches[i] = m_scorches[i+1];
		}
		m_numScorches--;
	}

	m_scorches[m_numScorches].location = location;
	m_scorches[m_numScorches].radius = radius;
	m_scorches[m_numScorches].scorchType = type;
	m_numScorches++;
	// Not rebuilt at once: every shell of a big fight added one, and each rebuilt every scorch through
	// two whole-buffer locks, 5% of a pass's CPU with 1443 units fighting (2026-12-17).  updateScorches
	// takes them in after NEW_MARK_FRAMES, under the blast that made them.
	m_scorchesPending = TRUE;
#endif	
}


Bool BaseHeightMapRenderObjClass::isInSight(Real x, Real y)
{
	// the ground drawn past the playable edge has no fog of its own, so it goes by the edge beside it
	Region3D playable;
	TheTerrainLogic->getExtent(&playable);
	Coord3D at;
	at.set(max(playable.lo.x, min(x, playable.hi.x - 1.0f)), max(playable.lo.y, min(y, playable.hi.y - 1.0f)), 0.0f);
	return ThePartitionManager->getShroudStatusForPlayer(TheObserverCamera.getShroudPlayerIndex(), &at) == CELLSHROUD_CLEAR;
}

void BaseHeightMapRenderObjClass::addScorchOnceSeen(const Vector3 &location, Real radius, Scorches type)
{
	if (isInSight(location.X, location.Y)) {
		addScorch(location, radius, type);
	} else {
		const UnseenScorch scorch = { location, radius, type, FALSE };
		keepUntilSeen(scorch);
	}
}

void BaseHeightMapRenderObjClass::keepUntilSeen(const UnseenScorch &scorch)
{
	// no more than the ground holds once they are seen, the oldest out first
	if (m_unseenScorches.size() >= MAX_SCORCH_MARKS) {
		m_unseenScorches.erase(m_unseenScorches.begin());
	}
	m_unseenScorches.push_back(scorch);
}

//=============================================================================
// BaseHeightMapRenderObjClass::getStaticDiffuse
//=============================================================================
/** Gets the static diffuse color value for a terrain vertex.*/
//=============================================================================
Int BaseHeightMapRenderObjClass::getStaticDiffuse(Int x, Int y, Bool sunPerPixel)
{

	if (x<0) x = 0;
	if (y<0) y = 0;
	if (x >= m_map->getXExtent())
		x=m_map->getXExtent()-1;
	if (y >= m_map->getYExtent())
		y=m_map->getYExtent()-1;

	if (m_map == NULL) {
		return(0);
	}

	Vector3 l2r,n2f,normalAtTexel;
	Int vn0,un0,vp1,up1;
	const Int cellOffset = 1;

	vn0 = y-cellOffset;
	vp1 = y+cellOffset;
	if (vp1 >= m_map->getYExtent())
		vp1=m_map->getYExtent()-1;
	if (vn0<0) vn0 = 0;
	un0 = x-cellOffset;
	up1 = x+cellOffset;
	if (un0 < 0)
		un0=0;
	if (up1 >= m_map->getXExtent())
		up1=m_map->getXExtent()-1;

	const UnsignedByte heights[5] = { m_map->getHeight(x, y), m_map->getHeight(un0, y),
		m_map->getHeight(up1, y), m_map->getHeight(x, vn0), m_map->getHeight(x, vp1) };
	if (m_staticDiffuseStale || m_staticDiffuseFrame != WW3D::Get_Frame_Count() ||
			m_staticDiffuseCells.size() != (size_t)m_map->getXExtent()*m_map->getYExtent())
		refreshStaticDiffuseInputs();
	StaticDiffuseCell &cell = m_staticDiffuseCells[y*m_map->getXExtent() + x];
	// Each cell holds both answers, the whole light and the one without the sun, under the same heights.
	const Bool sameHeights = memcmp(cell.heights, heights, sizeof(heights)) == 0;
	if (sameHeights)
	{
		if (!sunPerPixel && cell.generation == m_staticDiffuseGeneration)
			return cell.diffuse;
		if (sunPerPixel && cell.sunlessGeneration == m_staticDiffuseGeneration)
			return cell.sunlessDiffuse;
	}

	Vector3 lightRay[MAX_GLOBAL_LIGHTS];
	const Coord3D *lightPos;

	for (Int lightIndex=0; lightIndex < TheGlobalData->m_numGlobalLights; lightIndex++)
	{
		lightPos=&TheGlobalData->m_terrainLightPos[lightIndex];
		lightRay[lightIndex].Set(-lightPos->x,-lightPos->y,	-lightPos->z);
	}

	//top-left sample
	l2r.Set(2*MAP_XY_FACTOR,0,MAP_HEIGHT_SCALE*(heights[2] - heights[1]));
	n2f.Set(0,2*MAP_XY_FACTOR,MAP_HEIGHT_SCALE*(heights[4] - heights[3]));

	Vector3::Normalized_Cross_Product(l2r,n2f, &normalAtTexel);

	VERTEX_FORMAT vertex;
	vertex.x=ADJUST_FROM_INDEX_TO_REAL(x);
	vertex.y=ADJUST_FROM_INDEX_TO_REAL(y);

	vertex.z=  ((float)heights[0])*MAP_HEIGHT_SCALE;
	vertex.u1=0;
	vertex.v1=0;
	vertex.u2=1;
	vertex.v2=1;

	RTS3DScene *pMyScene = (RTS3DScene *)Scene;
	if (pMyScene) {
		// Stack iterator: this runs per vertex of every extra-blend tile each frame,
		// and a heap one cost two allocator critical sections per call.
		RefRenderObjListIterator it(pMyScene->getLightList());
		doTheLight(&vertex, lightRay, &normalAtTexel, &it, 1.0f, sunPerPixel);
	} else {
		doTheLight(&vertex, lightRay, &normalAtTexel, NULL, 1.0f, sunPerPixel);
	}
	if (!sameHeights)
	{	// new heights retire the other answer too
		memcpy(cell.heights, heights, sizeof(heights));
		cell.generation = 0;
		cell.sunlessGeneration = 0;
	}
	if (sunPerPixel)
	{
		cell.sunlessDiffuse = vertex.diffuse;
		cell.sunlessGeneration = m_staticDiffuseGeneration;
	}
	else
	{
		cell.diffuse = vertex.diffuse;
		cell.generation = m_staticDiffuseGeneration;
	}
	return vertex.diffuse;
}

//=============================================================================
// BaseHeightMapRenderObjClass::refreshStaticDiffuseInputs
//=============================================================================
/** Walks everything getStaticDiffuse reads apart from the heights, as raw 32-bit words, against
the copy taken when the cached cells were filled.  The first word that differs turns the rest of
the walk into the new copy and retires every cell.  Bits rather than values, because equal bits
in are what guarantee an equal answer out.  getStaticDiffuse walks it once a render frame, and the
3-way pass at its start; the frame count alone is not enough, because a map loading changes the
lighting while no frame is drawn (the time of day is set after the roads have asked for theirs),
so staticLightingChanged, initHeightData and Notify_Added mark it stale as well. */
//=============================================================================
namespace
{
	struct StaticDiffuseInputWalk
	{
		std::vector<UnsignedInt> &row;
		size_t pos;
		Bool changed;

		StaticDiffuseInputWalk(std::vector<UnsignedInt> &r) : row(r), pos(0), changed(false) {}

		void bits(const void *p, size_t bytes)	// bytes is a multiple of four
		{
			for (size_t i = 0; i < bytes; i += sizeof(UnsignedInt)) {
				UnsignedInt word;
				memcpy(&word, (const unsigned char *)p + i, sizeof(word));
				if (!changed && pos < row.size() && row[pos] == word) {
					++pos;
					continue;
				}
				if (!changed) {
					row.resize(pos);
					changed = true;
				}
				row.push_back(word);
				++pos;
			}
		}
	};
}

void BaseHeightMapRenderObjClass::refreshStaticDiffuseInputs(void)
{
	const Bool firstWalk = m_staticDiffuseInputs.empty();
	StaticDiffuseInputWalk walk(m_staticDiffuseInputs);

	const Int numLights = TheGlobalData->m_numGlobalLights;
	const Int useDepthFade = m_useDepthFade;
	const Int shape[4] = { m_map->getXExtent(), m_map->getYExtent(), m_map->getBorderSizeInline(), numLights };
	walk.bits(shape, sizeof(shape));
	/* Tiles that leave the sun to the pixel read neither the sun's direction nor its colour, and their
		 ambient is the one the day and night cycle holds still (DayNight_bakedTerrainAmbient), so the
		 cycle's steps do not retire every cell.  A change of mode is a whole rebuild, which marks the
		 cells stale anyway; the mode is walked too. */
	const Int sunApart = sunPerPixelBaked() ? 1 : 0;
	walk.bits(&sunApart, sizeof(sunApart));
	if (!sunApart) {
		walk.bits(TheGlobalData->m_terrainLightPos, numLights*sizeof(Coord3D));
		walk.bits(TheGlobalData->m_terrainDiffuse, numLights*sizeof(RGBColor));
	}
	const RGBColor bakedAmbient = DayNight_bakedTerrainAmbient(TheGlobalData->m_terrainAmbient[0], sunApart != 0);
	walk.bits(&bakedAmbient, sizeof(RGBColor));
	walk.bits(&TheGlobalData->m_waterPositionZ, sizeof(Real));
	walk.bits(&useDepthFade, sizeof(useDepthFade));
	walk.bits(&m_depthFade, sizeof(m_depthFade));
	walk.bits(&Scene, sizeof(Scene));
	if (Scene) {
		// the same list, in the same order, that doTheLight walks
		RefRenderObjListIterator it(((RTS3DScene *)Scene)->getLightList());
		for (it.First(); !it.Is_Done(); it.Next()) {
			LightClass *pLight = (LightClass*)it.Peek_Obj();
			const Int type = pLight->Get_Type();
			double range[2];
			Vector3 diffuse, ambient;
			pLight->Get_Far_Attenuation_Range(range[0], range[1]);
			pLight->Get_Diffuse(&diffuse);
			pLight->Get_Ambient(&ambient);
			walk.bits(&type, sizeof(type));
			walk.bits(&pLight->Get_Transform(), sizeof(Matrix3D));
			walk.bits(range, sizeof(range));
			walk.bits(&diffuse, sizeof(diffuse));
			walk.bits(&ambient, sizeof(ambient));
		}
	}

	m_staticDiffuseStale = false;
	m_staticDiffuseFrame = WW3D::Get_Frame_Count();
	if (!walk.changed && walk.pos == m_staticDiffuseInputs.size())
		return;

	m_terrainContentVersion++;
	if (!firstWalk)
		m_skirtRelight = TRUE;	// the light it baked moved (relightSkirt); a first walk only learns what it was built with
	m_staticDiffuseInputs.resize(walk.pos);
	const size_t cells = (size_t)shape[0]*shape[1];
	if (++m_staticDiffuseGeneration == 0 || m_staticDiffuseCells.size() != cells) {
		m_staticDiffuseCells.assign(cells, StaticDiffuseCell());
		m_staticDiffuseGeneration = 1;
	}
}

//=============================================================================
// BaseHeightMapRenderObjClass::On_Frame_Update
//=============================================================================
/** Updates the diffuse color values in the vertices as affected by the dynamic lights.*/
//=============================================================================
void BaseHeightMapRenderObjClass::On_Frame_Update(void)
{	

}

//=============================================================================
// BaseHeightMapRenderObjClass::unitMoved
//=============================================================================
/** Tell that a unit moved.*/
//=============================================================================
void BaseHeightMapRenderObjClass::unitMoved( Object *unit )
{
	if (m_treeBuffer) {
		m_treeBuffer->unitMoved(unit);
	}
}

//=============================================================================
// BaseHeightMapRenderObjClass::touchesTree
//=============================================================================
Bool BaseHeightMapRenderObjClass::touchesTree( const Object *unit ) const
{
	return m_treeBuffer != NULL && m_treeBuffer->touchesTree(unit);
}

//=============================================================================
// BaseHeightMapRenderObjClass::swayTreesUnderAircraft
//=============================================================================
void BaseHeightMapRenderObjClass::swayTreesUnderAircraft(const Coord3D &position, Real aircraftRadius)
{
	if (m_treeBuffer) {
		m_treeBuffer->swayUnderAircraft(position, aircraftRadius);
	}
}

//=============================================================================
// BaseHeightMapRenderObjClass::removeTreesAndPropsForConstruction
//=============================================================================
/** Tell of a placement, anybody's, before the structure is made. */
//=============================================================================
void BaseHeightMapRenderObjClass::removeTreesAndPropsForConstruction(const Coord3D* pos, const GeometryInfo& geom, Real angle )
{
	const UnseenSite site = { *pos, geom, angle, INVALID_ID, TRUE };
	m_unseenSites.push_back(site);
}

void BaseHeightMapRenderObjClass::clearOnceKnown(const Object *structure, Bool built)
{
	const UnseenSite site = { *structure->getPosition(), structure->getGeometryInfo(), structure->getOrientation(),
		structure->getID(), built };
	m_unseenSites.push_back(site);
}

/** In sight, the player's own or an ally's, or standing in the picture the fog keeps of the place. */
static Bool isKnownToLocalPlayer(const Object *structure)
{
	const PartitionData *partition = structure->friend_getPartitionData();
	const GhostObject *ghost = partition ? partition->getGhostObject() : NULL;
	return !BuildAssistant_isHiddenFromLocalPlayer(structure)
		|| (ghost && ghost->hasSnapShot(ThePlayerList->getLocalPlayer()->getPlayerIndex()));
}

//=============================================================================
// BaseHeightMapRenderObjClass::clearKnownSites
//=============================================================================
/** The trees, props and grass go from under every structure the player has come to know of.*/
//=============================================================================
void BaseHeightMapRenderObjClass::clearKnownSites(void)
{
	FoliagePlacement::settleSites(m_unseenSites, [](UnseenSite &site) {
		if (site.structure == INVALID_ID) {
			// the newest structure on the very spot is what the placement was for
			for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject()) {
				if (obj->isKindOf(KINDOF_STRUCTURE) && obj->getPosition()->x == site.pos.x && obj->getPosition()->y == site.pos.y && obj->getID() > site.structure)
					site.structure = obj->getID();
			}
		}
		const Object *structure = TheGameLogic->findObjectByID(site.structure);
		if (structure == NULL)
			return FoliagePlacement::SITE_GONE;
		return isKnownToLocalPlayer(structure) ? FoliagePlacement::SITE_KNOWN : FoliagePlacement::SITE_UNSEEN;
	}, [this](const UnseenSite &site) {
		if (site.built && m_treeBuffer) {
			m_treeBuffer->removeTreesForConstruction(&site.pos, site.geom, site.angle);
		}
		if (site.built && m_propBuffer) {
			m_propBuffer->removePropsForConstruction(&site.pos, site.geom, site.angle);
		}
		if (m_grassBuffer) {
			m_grassBuffer->clearFootprint(&site.pos, site.geom, site.angle);
		}
	});
}

//=============================================================================
// BaseHeightMapRenderObjClass::addTree
//=============================================================================
/** Adds a tree to the tree buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::addTree(DrawableID id, Coord3D location, Real scale, Real angle,
								Real randomScaleAmount,  const W3DTreeDrawModuleData *data)
{
	if (m_treeBuffer) {
		m_treeBuffer->addTree(id, location, scale, angle, randomScaleAmount, data); 
	}
};

//=============================================================================
// BaseHeightMapRenderObjClass::removeTree
//=============================================================================
/** Adds a tree to the tree buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::removeTree(DrawableID id)
{
	if (m_treeBuffer) {
		m_treeBuffer->removeTree(id); 
	}
};

//=============================================================================
// BaseHeightMapRenderObjClass::removeAllTrees
//=============================================================================
/** Adds a tree to the tree buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::removeAllTrees()
{
	if (m_treeBuffer) {
		m_treeBuffer->clearAllTrees(); 
	}
};

//=============================================================================
// BaseHeightMapRenderObjClass::updateTreePosition
//=============================================================================
/** Updates a tree's position and angle in the tree buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::stepTrees(void)
{
	m_treeBuffer->stepTrees();
	if (m_grassBuffer)
		m_grassBuffer->stepBurning(m_treeBuffer);
	if (m_skirtTrees)
		m_skirtTrees->stepTrees();	// the breeze and the pause; nothing of it topples
	if (m_skirtTrees && m_skirtTrees->holdsFractalTrees() != TheGlobalData->m_fractalTrees)
		m_skirtSceneryStale = TRUE;	// placed again whole, since the other models fill its buffers differently
	// The skirt's scenery, once the skirt is built: here at the sync point, outside the logic window,
	// since the time of day and the weather it picks models by are a script's to change.  Never while the
	// load screen draws (the map's trees and objects, which say what grows there, may be half in).
	const UnsignedInt SKIRT_SCENERY_REBUILD_FRAMES = 150;
	if (m_skirtTrees && m_skirtSceneryStale && m_skirtEdgeValid && !m_skirtStale && !TheGlobalData->m_loadScreenRender
		&& !LogicThread::isInsideWindow()
		&& (m_skirtSceneryFrame == 0 || WW3D::Get_Frame_Count() - m_skirtSceneryFrame >= SKIRT_SCENERY_REBUILD_FRAMES)) {
		m_skirtSceneryFrame = max(1u, WW3D::Get_Frame_Count());
		buildSkirtScenery();
	}
	if (m_grassBuffer) {
		m_grassBuffer->takeBreezeForDraw();
		// the foliage's grid, once a map and only with the option on: it reads the water off
		// TheTerrainLogic and the structures off TheGameLogic, which a sync point outside the window may
		if (!LogicThread::isInsideWindow()) {
			m_grassBuffer->classifyIfWanted(m_map, m_treeBuffer);
			m_grassBuffer->clearNewStructures();	// a script's or an OCL's, which no placement reported
			if (TheTerrainTracksRenderObjClassSystem != NULL && m_grassBuffer->liesDown())
				TheTerrainTracksRenderObjClassSystem->holdGrassDown();
		}
	}
	// not while the load screen draws: the fog may not lie on the map yet
	if (!LogicThread::isInsideWindow() && !TheGlobalData->m_loadScreenRender) {
		clearKnownSites();
		FoliagePlacement::settleSites(m_unseenScorches, [](const UnseenScorch &scorch) {
			return isInSight(scorch.location.X, scorch.location.Y) ? FoliagePlacement::SITE_KNOWN : FoliagePlacement::SITE_UNSEEN;
		}, [this](const UnseenScorch &scorch) {
			if (scorch.dug)
				addCrater(scorch.location, scorch.radius);
			else
				addScorch(scorch.location, scorch.radius, scorch.type);
		});
		if (m_grassBuffer)
			m_grassBuffer->clearSeenBlasts();
	}
}

void BaseHeightMapRenderObjClass::takeWaypointsForRender(void)
{
	m_waypointBuffer->takeReadsForRender();
}

void BaseHeightMapRenderObjClass::takePropShroudForRender(void)
{
	m_propBuffer->takeShroudForRender();
}

//=============================================================================
Bool BaseHeightMapRenderObjClass::updateTreePosition(DrawableID id, Coord3D location, Real angle)
{
	if (m_treeBuffer) {
		return m_treeBuffer->updateTreePosition(id, location, angle);
	}
	return false;
};

//=============================================================================
// BaseHeightMapRenderObjClass::addProp
//=============================================================================
/** Adds a prop to the prop buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::addProp(Int id, Coord3D location, Real angle, Real scale, 
																					const AsciiString &modelName)
{
	if (m_propBuffer) {
		m_propBuffer->addProp(id, location, angle, scale, modelName);
	}
};


//=============================================================================
// BaseHeightMapRenderObjClass::addModelShadow
//=============================================================================
/** Hands a model's shadow to the tree buffer.  Trees the map placed as real objects are drawn by
their own draw module and never reach that buffer, so this is how their silhouette gets cast with
the batched ones. */
//=============================================================================
Bool BaseHeightMapRenderObjClass::addModelShadow(DrawableID id, RenderObjClass *robj)
{
	if (m_treeBuffer) {
		return m_treeBuffer->addModelShadow(id, robj);
	}
	return false;
}

//=============================================================================
// BaseHeightMapRenderObjClass::removeModelShadow
//=============================================================================
/** Takes one back out again. */
//=============================================================================
void BaseHeightMapRenderObjClass::removeModelShadow(DrawableID id)
{
	if (m_treeBuffer) {
		m_treeBuffer->removeModelShadow(id);
	}
}

//=============================================================================
// BaseHeightMapRenderObjClass::removeProp
//=============================================================================
/** Adds a prop to the prop buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::removeProp(Int id)
{
	if (m_propBuffer) {
		m_propBuffer->removeProp(id); 
	}
};

//=============================================================================
// BaseHeightMapRenderObjClass::removeAllProps
//=============================================================================
/** Adds a prop to the prop buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::removeAllProps()
{
	if (m_propBuffer) {
		m_propBuffer->clearAllProps(); 
	}
};

//=============================================================================
// BaseHeightMapRenderObjClass::notifyShroudChanged
//=============================================================================
/** Notifies that the local shroud changed.*/
//=============================================================================
void BaseHeightMapRenderObjClass::notifyShroudChanged(void)
{
	if (m_propBuffer) {
		m_propBuffer->notifyShroudChanged();
	}
};

//=============================================================================
// BaseHeightMapRenderObjClass::addTerrainBib
//=============================================================================
/** Adds a terrainBib to the bib buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::addTerrainBib(Vector3 corners[4], 
																						ObjectID id, Bool highlight)
{
	m_bibBuffer->addBib(corners, id, highlight); 
};

//=============================================================================
// BaseHeightMapRenderObjClass::addTerrainBib
//=============================================================================
/** Adds a terrainBib to the bib buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::addTerrainBibDrawable(Vector3 corners[4], 
																						DrawableID id, Bool highlight)
{
	m_bibBuffer->addBibDrawable(corners, id, highlight); 
};

//=============================================================================
// BaseHeightMapRenderObjClass::removeAllTerrainBibs
//=============================================================================
/** Removes all terrainBib highlighting from the bib buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::removeTerrainBibHighlighting()
{
	m_bibBuffer->removeHighlighting(  ); 
};

//=============================================================================
// BaseHeightMapRenderObjClass::removeAllTerrainBibs
//=============================================================================
/** Removes all terrainBibs from the bib buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::removeAllTerrainBibs()
{
	m_bibBuffer->clearAllBibs(  ); 
};

//=============================================================================
// BaseHeightMapRenderObjClass::removeTerrainBib
//=============================================================================
/** Removes a terrainBib from the bib buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::removeTerrainBib(ObjectID id)
{
	m_bibBuffer->removeBib( id ); 
};

//=============================================================================
// BaseHeightMapRenderObjClass::removeTerrainBib
//=============================================================================
/** Removes a terrainBib from the bib buffer.*/
//=============================================================================
void BaseHeightMapRenderObjClass::removeTerrainBibDrawable(DrawableID id)
{
	m_bibBuffer->removeBibDrawable( id ); 
};

//=============================================================================
// BaseHeightMapRenderObjClass::staticLightingChanged
//=============================================================================
/** Notification that all lighting needs to be recalculated. */
//=============================================================================
void BaseHeightMapRenderObjClass::staticLightingChanged( void )
{
	// Cause the terrain to get updated with new lighting.
	m_needFullUpdate = true;
	m_staticDiffuseStale = true;	// before the roads below ask for theirs
	m_terrainContentVersion++;
	m_skirtStale = TRUE;	// its light is baked in
	m_skirtSceneryStale = TRUE;	// its trees' light is baked at their one fill, and night or snow picks the models

	// Cause the scorches to get updated with new lighting.
	m_scorchesInBuffer = 0; // If we just allocated the buffers, we got no scorches in the buffer.
	m_curNumScorchVertices=0;
	m_curNumScorchIndices=0;
	m_roadBuffer->updateLighting();
	m_cliffWalls->lightingChanged();

	// the batched trees and the bibs bake the light into their vertices, and only refill on a change
	if (m_treeBuffer)
		m_treeBuffer->lightingChanged();
	if (m_bibBuffer)
		m_bibBuffer->lightingChanged();

}

//=============================================================================
// BaseHeightMapRenderObjClass::terrainHeightChanged
//=============================================================================
/** One cell of the terrain moved.  Everything the old whole-map path did *except* the whole-map
part: the scorches and the roads still get their lighting redone, because both sit on the ground
that just moved, and the ground itself joins a dirty rectangle for a partial rebuild. */
//=============================================================================
void BaseHeightMapRenderObjClass::terrainHeightChanged( Int x, Int y )
{
	/* One cell either side.  A vertex's lighting and normal are computed from its neighbours, so
		 rebuilding only the cell that moved leaves a seam of stale shading around it. */
	const Int PAD = 2;
	m_terrainContentVersion++;
	m_drawnRevision++;	// the map's samples moved; the half cell table follows at the next updateBlock
	if (!m_hasDirtyRegion)
	{
		m_dirtyRegion.lo.x = x - PAD;
		m_dirtyRegion.lo.y = y - PAD;
		m_dirtyRegion.hi.x = x + PAD;
		m_dirtyRegion.hi.y = y + PAD;
		m_hasDirtyRegion = true;
	}
	else
	{
		if (x - PAD < m_dirtyRegion.lo.x) m_dirtyRegion.lo.x = x - PAD;
		if (y - PAD < m_dirtyRegion.lo.y) m_dirtyRegion.lo.y = y - PAD;
		if (x + PAD > m_dirtyRegion.hi.x) m_dirtyRegion.hi.x = x + PAD;
		if (y + PAD > m_dirtyRegion.hi.y) m_dirtyRegion.hi.y = y + PAD;
	}

	/* Clamp to the map, here, before anyone can be handed this.
		 doPartialUpdate() clamps its own copy of the range for the vertex rebuild, but its extra-blend
		 and shoreline passes walk the *raw* range and only guard against negatives - there is no
		 upper bound in them at all.  WorldBuilder never noticed because an editor brush is always
		 inside the map; a foundation two cells from the far edge is not, and the reward for going
		 over is an out-of-bounds walk of the tile arrays and a heap that dies later, on another
		 thread, in ntdll, with nothing to point at. */
	if (m_map)
	{
		const Int maxX = m_map->getXExtent() - 1;
		const Int maxY = m_map->getYExtent() - 1;
		if (m_dirtyRegion.lo.x < 0 || m_dirtyRegion.lo.y < 0 ||
				m_dirtyRegion.hi.x > maxX || m_dirtyRegion.hi.y > maxY)
		{
			// Logged rather than silently clipped: this line appearing at all is the evidence that
			// the unguarded walk above was reachable in a real match.
			static Int clipped = 0;
			DEBUG_LOG(("TERRAIN DIRTY CLAMP #%d: (%d,%d)-(%d,%d) clipped into 0,0-%d,%d\n",
								 ++clipped, m_dirtyRegion.lo.x, m_dirtyRegion.lo.y,
								 m_dirtyRegion.hi.x, m_dirtyRegion.hi.y, maxX, maxY));
		}
		if (m_dirtyRegion.lo.x < 0) m_dirtyRegion.lo.x = 0;
		if (m_dirtyRegion.lo.y < 0) m_dirtyRegion.lo.y = 0;
		if (m_dirtyRegion.hi.x > maxX) m_dirtyRegion.hi.x = maxX;
		if (m_dirtyRegion.hi.y > maxY) m_dirtyRegion.hi.y = maxY;
		if (m_dirtyRegion.hi.x < m_dirtyRegion.lo.x || m_dirtyRegion.hi.y < m_dirtyRegion.lo.y)
			m_hasDirtyRegion = false;		// entirely off the map: nothing to redraw
	}

	// Cause the scorches to get updated with new lighting.
	m_scorchesInBuffer = 0;
	m_curNumScorchVertices = 0;
	m_curNumScorchIndices = 0;
	m_roadBuffer->updateLighting();
}

//=============================================================================
// BaseHeightMapRenderObjClass::takeDirtyRegion
//=============================================================================
Bool BaseHeightMapRenderObjClass::takeDirtyRegion( IRegion2D &region )
{
	if (!m_hasDirtyRegion)
		return false;

	region = m_dirtyRegion;
	m_hasDirtyRegion = false;
	return true;
}

//=============================================================================
// BaseHeightMapRenderObjClass::setTimeOfDay
//=============================================================================
/** When the time of day changes, the lighting changes and we need to update.

	DayNight_groundRetint answers other than FULL only inside a step of the day and night cycle's own
	light (DayNight_applyMapLight, through GameClient::refreshMapLight), so the Apocalypse's tint, a
	script's hour, the debug key and a map load still rebuild the whole ground as they always did.
	LIGHT_ONLY needs the tiles baked without the sun as well (sunPerPixelBaked): the direction and the
	diffuse reach them every frame and the cycle's ambient rides on as a shader term, so only the trees
	and bibs, which bake all of it, refill.  SPREAD relights the ground over frames. */
//=============================================================================
void BaseHeightMapRenderObjClass::setCloudStrength( Real strength )
{
	if (m_stageTwoTexture)
		m_stageTwoTexture->setStrength(strength);
}

void BaseHeightMapRenderObjClass::setTimeOfDay( TimeOfDay tod )
{
	m_cliffWalls->lightingChanged();
	const Int retint = DayNight_groundRetint();
	if ((retint == DAYNIGHT_GROUND_LIGHT_ONLY || retint == DAYNIGHT_GROUND_LIGHT_AND_TREES) && sunPerPixelBaked())
	{
		// the few things that bake the whole light and are cheap to refill: the scorches and the bridges
		m_scorchesInBuffer = 0;
		m_curNumScorchVertices = 0;
		m_curNumScorchIndices = 0;
		if (m_bridgeBuffer)
			m_bridgeBuffer->lightingChanged();
		// the trees and bibs, up to eight buffers of 30000 vertices, only on the cycle's coarser steps,
		// and the GroundFoliage pieces and the trees past the map's edge with them: left out, they kept
		// the noon's light all night
		if (retint == DAYNIGHT_GROUND_LIGHT_AND_TREES)
		{
			if (m_treeBuffer)
				m_treeBuffer->lightingChanged();
			if (m_skirtTrees)
				m_skirtTrees->lightingChanged();
			if (m_bibBuffer)
				m_bibBuffer->lightingChanged();
			if (m_grassBuffer)
				m_grassBuffer->lightingChanged();
		}
		return;
	}
	if (retint == DAYNIGHT_GROUND_SPREAD)
	{
		// only the light moved, so the ground past the edge is lit again (relightSkirt): built again it
		// held the picture still for a third of a second on every step.  A build already owed stays owed.
		const Bool skirtWasStale = m_skirtStale;
		spreadLightingChanged();
		if (!skirtWasStale && m_skirtStale)
		{
			m_skirtStale = FALSE;
			m_skirtRelight = TRUE;
		}
		return;
	}
	staticLightingChanged();
}

//=============================================================================
// BaseHeightMapRenderObjClass::Notify_Added
//=============================================================================
/** W3D render object method, we use it to add ourselves to tthe update 
list, so On_Frame_Update gets called. */
//=============================================================================
void BaseHeightMapRenderObjClass::Notify_Added(SceneClass * scene)
{
	RenderObjClass::Notify_Added(scene);
	scene->Register(this,SceneClass::ON_FRAME_UPDATE);
	m_staticDiffuseStale = true;	// getStaticDiffuse lights through this scene's lights now
}

//=============================================================================
// BaseHeightMapRenderObjClass::updateCenter
//=============================================================================
/** Updates the positioning of the drawn portion of the height map in the 
heightmap.  As the view slides around, this determines what is the actually
rendered portion of the terrain.  Only a 96x96 section is rendered at any time, 
even though maps can be up to 1024x1024.  This function determines which subset
is rendered. */
//=============================================================================
void BaseHeightMapRenderObjClass::updateCenter(CameraClass *camera , RefRenderObjListIterator *pLightsIterator)
{
	if (m_map==NULL) {
		return;
	}
	if (m_updating) {
		return;
	}

	if (m_treeBuffer) {
		m_treeBuffer->doFullUpdate();	// Tell the trees to update for view change.
	}
	if (m_propBuffer) {
		m_propBuffer->doFullUpdate();	// Tell the trees to update for view change.
	}
	if (m_skirtTrees) {
		m_skirtTrees->doFullUpdate();
	}
	if (m_skirtProps) {
		m_skirtProps->doFullUpdate();
	}
	m_updating = true;
#ifdef DO_ROADS
	if (m_roadBuffer) {
		m_roadBuffer->updateCenter();
	}
#endif
	if (m_needFullUpdate) {
		m_bridgeBuffer->doFullUpdate();
		m_bridgeBuffer->updateCenter(camera, pLightsIterator);
		m_updating = false;
		return;
	}
	m_bridgeBuffer->updateCenter(camera, pLightsIterator);
	m_updating = false;
}

//=============================================================================
// BaseHeightMapRenderObjClass::Render
//=============================================================================
/** Renders (draws) the terrain. */
//=============================================================================
//DECLARE_PERF_TIMER(Terrain_Render)

void BaseHeightMapRenderObjClass::Render(RenderInfoClass & rinfo)
{

}

/**Render parts of terrain that are along the coast line and have vertices directly under the
water plane.  Applying a custom render to these polygons allows for a smoother land->water
transition*/
/** One shoreline tile into the batch: its four corners as EA had them, or, with the tiles subdivided,
its nine half cell points on the drawn ground, cut as the tiles cut the cell.  A point between the
corners takes the depth alpha the corners' plane gives it, less what the ground rose there
(drawnHalfZ against that plane), so the soft edge follows the water's depth over the new shape. */
void BaseHeightMapRenderObjClass::addShoreLineTile(const shoreLineTileInfo *shoreInfo, Bool flip,
	VertexFormatXYZNDUV2 *&vb, UnsignedShort *&ib, Int &vertexCount, Int &indexCount)
{
	const Real t[4] = { shoreInfo->t0, shoreInfo->t1, shoreInfo->t2, shoreInfo->t3 };
	const Bool flipped = flip != FALSE;
	if (!m_subdivided) {
		for (Int k = 0; k < 4; k++) {
			vb->x = shoreInfo->verts[k*3];
			vb->y = shoreInfo->verts[k*3+1];
			vb->z = shoreInfo->verts[k*3+2];
			vb->nx=0;	//filling these to keep AGP write buffer happy.
			vb->ny=0;
			vb->nz=0;
			vb->diffuse=0;
			vb->u1=t[k];
			vb->v1=0;
			vb->u2=0;
			vb->v2=0;
			vb++;
		}
		ib = TerrainSubdivide::quad(ib, vertexCount, vertexCount+1, vertexCount+2, vertexCount+3, flipped);
		vertexCount += 4;
		indexCount += 6;
		return;
	}
	const Int x = shoreInfo->m_xy & 0xffff;
	const Int y = shoreInfo->m_xy >> 16;
	const Real z[4] = { shoreInfo->verts[2], shoreInfo->verts[5], shoreInfo->verts[8], shoreInfo->verts[11] };
	const Real transparentDepth = TheWaterTransparency->m_transparentWaterDepth*TheWaterTransparency->m_minWaterOpacity;
	const Real depthScaleFactor = transparentDepth > 0.0f ? 1.0f/transparentDepth : 0.0f;
	for (Int b = 0; b < 3; b++) {
		for (Int a = 0; a < 3; a++) {
			const Real drawnZ = drawnHalfZ(2*x + a, 2*y + b);
			vb->x = shoreInfo->verts[0] + a*0.5f*MAP_XY_FACTOR;
			vb->y = shoreInfo->verts[1] + b*0.5f*MAP_XY_FACTOR;
			vb->z = drawnZ;
			vb->nx=0;
			vb->ny=0;
			vb->nz=0;
			vb->diffuse=0;
			vb->u1=TerrainSubdivide::plane(t, flipped, a, b)
				- (drawnZ - TerrainSubdivide::plane(z, flipped, a, b))*depthScaleFactor;
			vb->v1=0;
			vb->u2=0;
			vb->v2=0;
			vb++;
		}
	}
	ib = TerrainSubdivide::cell(ib, vertexCount, flipped);
	vertexCount += 9;
	indexCount += 24;
}

void BaseHeightMapRenderObjClass::renderShoreLines(CameraClass *pCamera)
{
	if (!TheGlobalData->m_isWorldBuilder)	//use faster version optimized for game and not world builder?
	{	renderShoreLinesSorted(pCamera);
		return;
	}

	m_numVisibleShoreLineTiles=0;

	if (!TheGlobalData->m_showSoftWaterEdge || TheWaterTransparency->m_transparentWaterDepth==0 || m_numShoreLineTiles == 0)
		return;

	//Check if video card is capable of using this effect
	if (DX8Wrapper::getBackBufferFormat() != WW3D_FORMAT_A8R8G8B8)
		return;	//can't apply effect on cards without destination alpha

	Int vertexCount = 0;
	Int indexCount = 0;
	Int drawEdgeY=m_map->getDrawOrgY()+m_map->getDrawHeight()-1;
	Int drawEdgeX=m_map->getDrawOrgX()+m_map->getDrawWidth()-1;
	if (drawEdgeX > (m_map->getXExtent()-1))
		drawEdgeX = m_map->getXExtent()-1;
	if (drawEdgeY > (m_map->getYExtent()-1))
		drawEdgeY = m_map->getYExtent()-1;
	Int drawStartX=m_map->getDrawOrgX();
	Int drawStartY=m_map->getDrawOrgY();
	Int j=0;

	ShaderClass unlitShader=ShaderClass::_PresetOpaque2DShader;
	unlitShader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
	DX8Wrapper::Set_Shader(unlitShader);
	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	DX8Wrapper::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	DX8Wrapper::Set_Texture(0,m_destAlphaTexture);
	DX8Wrapper::Set_Transform(D3DTS_WORLD,Matrix3D(1));
	//Enabled writes to destination alpha only
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_ALPHA);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0,  D3DTSS_TEXCOORDINDEX, 0);
	// a subdivided tile is nine vertices and four quads, on the ground's half cells (addShoreLineTile)
	const Int tileVerts = m_subdivided ? 9 : 4;
	const Int tileIndices = m_subdivided ? 24 : 6;

	while (j != m_numShoreLineTiles)
	{
		DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,DEFAULT_MAX_BATCH_SHORELINE_TILES*tileVerts);
		DynamicIBAccessClass ib_access(BUFFER_TYPE_DYNAMIC_DX8,DEFAULT_MAX_BATCH_SHORELINE_TILES*tileIndices);

		{	//Need to put this in another code block so vb/ib gets automatically locked/unlocked by destructors
			DynamicVBAccessClass::WriteLockClass lock(&vb_access);
			VertexFormatXYZNDUV2 *vb= lock.Get_Formatted_Vertex_Array();
			DynamicIBAccessClass::WriteLockClass lockib(&ib_access);
			UnsignedShort *ib=lockib.Get_Index_Array();
			if (!ib || !vb)
			{	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_RED);
				return;
			}

			try {
			//Loop over visible terrain and extract all the tiles that need shoreline blend
			for (; j<m_numShoreLineTiles; j++)
			{
				if (vertexCount >= (DEFAULT_MAX_BATCH_SHORELINE_TILES*tileVerts))
					break;	//no room in vertex buffer

				shoreLineTileInfo *shoreInfo=&m_shoreLineTilePositions[j];

				Int x = shoreInfo->m_xy & 0xffff;
				Int y = shoreInfo->m_xy >> 16;

				if (x >= drawStartX && x < drawEdgeX &&	y >= drawStartY && y < drawEdgeY)
				{	//this tile is inside visible region
					addShoreLineTile(shoreInfo, m_subdivided ? drawnFlip(x,y) : m_map->getQuickFlipState(x,y), vb, ib, vertexCount, indexCount);
				}
			}
			IndexBufferExceptionFunc();
			} catch(...) {
				IndexBufferExceptionFunc();
			}
		}//lock and fill ib/vb

		if (indexCount > 0 && vertexCount > 0)
		{
			DX8Wrapper::Set_Index_Buffer(ib_access,0);
			DX8Wrapper::Set_Vertex_Buffer(vb_access);
			DX8Wrapper::Draw_Triangles(	0,indexCount/3, 0,	vertexCount);	//draw a quad, 2 triangles, 4 verts
			m_numVisibleShoreLineTiles += indexCount/tileIndices;
		}

		vertexCount=0;
		indexCount=0;
	}//for all shore tiles

	//Disable writes to destination alpha
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_RED);
	ShaderClass::Invalidate();
}

/** Whether any of a shore tile can be on the screen.  The drawn stretch of the map is far wider than the
	* view, and laying a tile the camera does not see costs what laying one it does.  A tile over and
	* above its corners leaves room for the subdivided ground's own shape between them. */
static Bool isShoreTileInView(const Real *corners, const CameraClass &camera)
{
	const Real lowest = min(min(corners[2], corners[5]), min(corners[8], corners[11]));
	const Real highest = max(max(corners[2], corners[5]), max(corners[8], corners[11]));
	const Vector3 centre(corners[0] + 0.5f*MAP_XY_FACTOR, corners[1] + 0.5f*MAP_XY_FACTOR, 0.5f*(lowest + highest));
	return !camera.Cull_Sphere(SphereClass(centre, 2.0f*MAP_XY_FACTOR + 0.5f*(highest - lowest)));
}

/**Render parts of terrain that are along the coast line and have vertices directly under the
water plane.  Applying a custom render to these polygons allows for a smoother land->water
transition.  This version is exactly like the one above but optimized for the case where tiles
are assumed to be sorted.  Not used by World Builder. */
void BaseHeightMapRenderObjClass::renderShoreLinesSorted(CameraClass *pCamera)
{
	m_numVisibleShoreLineTiles=0;

	if (!TheGlobalData->m_showSoftWaterEdge || TheWaterTransparency->m_transparentWaterDepth==0 || m_numShoreLineTiles == 0)
		return;

	//Check if video card is capable of using this effect
	if (DX8Wrapper::getBackBufferFormat() != WW3D_FORMAT_A8R8G8B8)
		return;	//can't apply effect on cards without destination alpha

	Int vertexCount = 0;
	Int indexCount = 0;
	Int drawEdgeY=m_map->getDrawOrgY()+m_map->getDrawHeight()-1;
	Int drawEdgeX=m_map->getDrawOrgX()+m_map->getDrawWidth()-1;
	if (drawEdgeX > (m_map->getXExtent()-1))
		drawEdgeX = m_map->getXExtent()-1;
	if (drawEdgeY > (m_map->getYExtent()-1))
		drawEdgeY = m_map->getYExtent()-1;
	Int drawStartX=m_map->getDrawOrgX();
	Int drawStartY=m_map->getDrawOrgY();

	if (m_shoreLineSortInfosXMajor)	//map is wider than taller.
	{
		//Clamp the major map axis to available shoreline tiles.
		if (m_shoreLineTileSortMinCoordinate > drawStartX)
			drawStartX=m_shoreLineTileSortMinCoordinate;
		if ((m_shoreLineTileSortMaxCoordinate+1) < drawEdgeX)
			drawEdgeX=(m_shoreLineTileSortMaxCoordinate+1);
		if ((drawEdgeX-drawStartX) <= 0)
			return;	//nothing to draw
	}
	else
	{
		//Clamp the major map axis to available shoreline tiles.
		if (m_shoreLineTileSortMinCoordinate > drawStartY)
			drawStartY=m_shoreLineTileSortMinCoordinate;
		if ((m_shoreLineTileSortMaxCoordinate+1) < drawEdgeY)
			drawEdgeY=(m_shoreLineTileSortMaxCoordinate+1);
	
		if ((drawEdgeY-drawStartY) <= 0)
			return;	//nothing to draw
	}

	ShaderClass unlitShader=ShaderClass::_PresetOpaque2DShader;
	unlitShader.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
	DX8Wrapper::Set_Shader(unlitShader);
	VertexMaterialClass *vmat=VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	DX8Wrapper::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	DX8Wrapper::Set_Texture(0,m_destAlphaTexture);
	DX8Wrapper::Set_Transform(D3DTS_WORLD,Matrix3D(1));
	//Enabled writes to destination alpha only
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_ALPHA);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0,  D3DTSS_TEXCOORDINDEX, 0);

	Bool isDone=FALSE;
	Int lastRenderedTile=0;
	// a subdivided tile is nine vertices and four quads, on the ground's half cells (addShoreLineTile)
	const Int tileVerts = m_subdivided ? 9 : 4;
	const Int tileIndices = m_subdivided ? 24 : 6;

	while (!isDone)
	{
		DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8,dynamic_fvf_type,DEFAULT_MAX_BATCH_SHORELINE_TILES*tileVerts);
		DynamicIBAccessClass ib_access(BUFFER_TYPE_DYNAMIC_DX8,DEFAULT_MAX_BATCH_SHORELINE_TILES*tileIndices);

		{	//Need to put this in another code block so vb/ib gets automatically locked/unlocked by destructors
			DynamicVBAccessClass::WriteLockClass lock(&vb_access);
			VertexFormatXYZNDUV2 *vb= lock.Get_Formatted_Vertex_Array();
			DynamicIBAccessClass::WriteLockClass lockib(&ib_access);
			UnsignedShort *ib=lockib.Get_Index_Array();
			if (!ib || !vb)
			{	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_RED);
				return;
			}

			try {
			//Loop over visible terrain and extract all the tiles that need shoreline blend
			// VC6 let these outlive their for(), and the flushVertexBuffer labels
			// below read them to record how far the batch got.
			Int x, y;
			if (m_shoreLineSortInfosXMajor)	//map is wider than taller.
			{
				for (x=drawStartX; x<drawEdgeX; x++)
				{	//figure out how many tiles are available in this column
					shoreLineTileSortInfo *sortInfo=&m_shoreLineSortInfos[x];

					if (!sortInfo->numTiles)
						continue;	//no tiles in this column.

					//Clamp visible area to actual tiles in this column
					Int startY=drawStartY;
					if (sortInfo->minTileCoordinate > startY)
						startY = sortInfo->minTileCoordinate;
					Int edgeY=drawEdgeY;
					if ((sortInfo->maxTileCoordinate+1) < edgeY)
						edgeY = sortInfo->maxTileCoordinate+1;

					if ((edgeY-startY) <= 0)
						continue;	//no tiles visible in this column.

					//Pointer to first tile in this column
					shoreLineTileInfo *shoreInfo=m_shoreLineTilePositions+sortInfo->tileStartIndex+lastRenderedTile;
					//Loop over tiles in this column and render visible ones
					for (Int k=lastRenderedTile; k<sortInfo->numTiles; k++)
					{
						Int tileY = shoreInfo->m_xy >> 16;
						if (tileY < startY)
						{	shoreInfo++;	//advance to next tile.
							continue;	//this tile is not visible
						}

						if (tileY >= edgeY)
							break;	//since tiles are x-sorted, there will not be any visible ones after this one.

						if (!isShoreTileInView(shoreInfo->verts, *pCamera))
						{	shoreInfo++;
							continue;
						}

						if (vertexCount >= (DEFAULT_MAX_BATCH_SHORELINE_TILES*tileVerts))
						{	lastRenderedTile=k;
							goto flushVertexBuffer0;
						}

						addShoreLineTile(shoreInfo, m_subdivided ? drawnFlip(x,tileY) : m_map->getQuickFlipState(x,tileY), vb, ib, vertexCount, indexCount);
						shoreInfo++;	//advance to next tile.
					}//looping over tiles in column
					lastRenderedTile=0;
				}//looping over all visible columns.
flushVertexBuffer0:
				drawStartX = x;	//record how far we've moved so far
				isDone = x >= drawEdgeX;
			}
			else
			{
				for (y=drawStartY; y<drawEdgeY; y++)
				{	//figure out how many tiles are available in this row
					shoreLineTileSortInfo *sortInfo=&m_shoreLineSortInfos[y];

					if (!sortInfo->numTiles)
						continue;	//no tiles in this row.

					//Clamp visible area to actual tiles in this row
					Int startX=drawStartX;
					if (sortInfo->minTileCoordinate > startX)
						startX = sortInfo->minTileCoordinate;
					Int edgeX=drawEdgeX;
					if ((sortInfo->maxTileCoordinate+1) < edgeX)
						edgeX = sortInfo->maxTileCoordinate+1;

					if ((edgeX-startX) <= 0)
						continue;	//no tiles visible in this row.

					//Pointer to first tile in this row
					shoreLineTileInfo *shoreInfo=m_shoreLineTilePositions+sortInfo->tileStartIndex+lastRenderedTile;
					//Loop over tiles in this row and render visible ones
					for (Int k=lastRenderedTile; k<sortInfo->numTiles; k++)
					{
						Int tileX = shoreInfo->m_xy & 0xffff;
						if (tileX < startX)
						{	shoreInfo++;	//advance to next tile.
							continue;	//this tile is not visible
						}

						if (tileX >= edgeX)
							break;	//since tiles are x-sorted, there will not be any visible ones after this one.

						if (!isShoreTileInView(shoreInfo->verts, *pCamera))
						{	shoreInfo++;
							continue;
						}

						if (vertexCount >= (DEFAULT_MAX_BATCH_SHORELINE_TILES*tileVerts))
						{	lastRenderedTile=k;
							goto flushVertexBuffer1;
						}

						addShoreLineTile(shoreInfo, m_subdivided ? drawnFlip(tileX,y) : m_map->getQuickFlipState(tileX,y), vb, ib, vertexCount, indexCount);
						shoreInfo++;	//advance to next tile.
					}//looping over tiles in row
					lastRenderedTile=0;
				}//looping over all visible rows.
flushVertexBuffer1:
				drawStartY = y;	//record how far we've moved so far
				isDone = y >= drawEdgeY;
				IndexBufferExceptionFunc();
			}
			} catch(...) {
				IndexBufferExceptionFunc();
			}
		}//lock and fill ib/vb

		if (indexCount > 0 && vertexCount > 0)
		{
			DX8Wrapper::Set_Index_Buffer(ib_access,0);
			DX8Wrapper::Set_Vertex_Buffer(vb_access);
			DX8Wrapper::Draw_Triangles(	0,indexCount/3, 0,	vertexCount);	//draw a quad, 2 triangles, 4 verts
			m_numVisibleShoreLineTiles += indexCount/tileIndices;
		}

		vertexCount=0;
		indexCount=0;
	}//for all shore tiles

	//Disable writes to destination alpha
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE,D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_RED);
	ShaderClass::Invalidate();
}

//=============================================================================
// BaseHeightMapRenderObjClass::renderTrees
//=============================================================================
/** Renders (draws) the trees. Since the trees are transparent, this has to be
called after flush. */
//=============================================================================
Int BaseHeightMapRenderObjClass::renderTreeShadowCasters(RenderInfoClass &sunInfo, CameraClass *sceneCamera, const SunShadowCasterCull &cull)
{
	if (!m_map || !Scene || !m_treeBuffer) return 0;
	DX8Wrapper::Set_Transform(D3DTS_WORLD, Transform);
	DX8Wrapper::Set_Material(m_vertexMaterialClass);
	RTS3DScene *scene = (RTS3DScene *)Scene;
	RefRenderObjListIterator lights(scene->getDynamicLights());
	m_treeBuffer->drawTrees(sceneCamera, &lights, &sunInfo.Camera);
	Int casters = m_treeBuffer->getSunCasterTrees() + m_treeBuffer->drawModelShadowCasters(sunInfo,cull);
	// the skirt's scenery: its trees whole, as the screen draws them, and its props the cull lets in
	if (m_skirtTrees && m_skirtTrees->getNumTrees() > 0) {
		DX8Wrapper::Set_Transform(D3DTS_WORLD, Transform);
		m_skirtTrees->drawTrees(sceneCamera, &lights, &sunInfo.Camera);
		casters += m_skirtTrees->getSunCasterTrees();
	}
	if (m_skirtProps)
		casters += m_skirtProps->drawPropCasters(sunInfo, cull);
	// the GroundFoliage option's upright pieces, as the screen drew them last; nothing with it off
	if (m_grassBuffer)
		casters += m_grassBuffer->drawGrassCasters(&sunInfo.Camera, Transform);
	return casters;
}

/** The GroundFoliage option's grass on its own, for the Ray Traced level, which draws it ahead of
	the trees so the sun's rays take it in and leave the batched trees, which no level's sun ever
	shadowed, unshaded (RTS3DScene::Flush).  Then renderTrees is called with grass FALSE. */
void BaseHeightMapRenderObjClass::renderGrass(CameraClass * camera)
{
#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_disableObjects) {
		return;
	}
#endif
	if (m_map == NULL || Scene == NULL || m_treeBuffer == NULL || m_grassBuffer == NULL) return;
	// the trees' flag that the terrain drew this pass, still up: drawTrees has not run yet
	if (m_treeBuffer->needToDraw()) {
		m_grassBuffer->drawGrass(camera, m_terrainContentVersion, Transform);
	}
}

void BaseHeightMapRenderObjClass::renderTrees(CameraClass * camera, Bool grass)
{
#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_disableObjects) {
		return;
	}
#endif
	if (m_map==NULL) return;
	if (Scene==NULL) return;
	if (m_treeBuffer) {
		// the trees' flag that the terrain drew this pass; drawTrees takes it down
		const Bool terrainPass = m_treeBuffer->needToDraw();
		Matrix3D tm(Transform);
		DX8Wrapper::Set_Transform(D3DTS_WORLD,tm);
		DX8Wrapper::Set_Material(m_vertexMaterialClass);
		RTS3DScene *pMyScene = (RTS3DScene *)Scene;
		RefRenderObjListIterator pDynamicLightsIterator(pMyScene->getDynamicLights());
		m_treeBuffer->drawTrees(camera, &pDynamicLightsIterator);
		if (m_skirtTrees && terrainPass) {
			if (m_skirtTrees->getNumTrees() > 0) {
				DX8Wrapper::Set_Transform(D3DTS_WORLD, tm);
				DX8Wrapper::Set_Material(m_vertexMaterialClass);
				m_skirtTrees->setIsTerrain();
				m_skirtTrees->drawTrees(camera, &pDynamicLightsIterator);
			}
		}
		if (m_grassBuffer && terrainPass && grass) {
			m_grassBuffer->drawGrass(camera, m_terrainContentVersion, tm);
		}
	}
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void BaseHeightMapRenderObjClass::crc( Xfer *xfer )
{
	// empty. jba [8/11/2003]	
}  // end CRC

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void BaseHeightMapRenderObjClass::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	xfer->xferSnapshot( m_treeBuffer );
	xfer->xferSnapshot( m_propBuffer );


}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void BaseHeightMapRenderObjClass::loadPostProcess( void )
{
	// The save holds the trees and props that stand, not which of them wait for a building to be seen:
	// under every one with a builder they do again.
	m_unseenSites.clear();
	for (const Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject()) {
		if (obj->isKindOf(KINDOF_STRUCTURE) && obj->getProducerID() != INVALID_ID)
			clearOnceKnown(obj, TRUE);
	}
	// the grass under every building a save holds: built ones never went through the map's objects
	if (m_grassBuffer) {
		m_grassBuffer->clearStructures();
	}
}  // end loadPostProcess

//=============================================================================
// The skirt: the ground past the heightmap's last sample (TerrainSkirt.h)
//=============================================================================

// Quads a chunk holds at most, in rows of this many: one 16-bit index buffer covers every chunk, and
// its blend layers, up to all but one of TerrainSkirt::MOST_LAYERS a quad.
static const Int SKIRT_CHUNK = 32;
static const Int SKIRT_CHUNK_QUADS = SKIRT_CHUNK*SKIRT_CHUNK*(TerrainSkirt::MOST_LAYERS - 1);

/// Whether the even-grid skirt quad at (qx, qy) lies wholly over a w by h map, and so goes under its ground (TerrainSkirt::SINK).
static Bool skirtQuadSunk(Int qx, Int qy, Int w, Int h)
{
	return qx >= 0 && qx+2 <= w-1 && qy >= 0 && qy+2 <= h-1;
}

/// The lowest map sample within one of (x, y), world z.
static Real skirtLowest(const UnsignedByte *data, Int x, Int y, Int w, Int h)
{
	Int lowest = 255;
	for (Int j = max(0, y-1); j <= min(h-1, y+1); j++)
		for (Int i = max(0, x-1); i <= min(w-1, x+1); i++)
			lowest = min(lowest, (Int)data[j*w + i]);
	return lowest*MAP_HEIGHT_SCALE;
}

/** Where corner (x, y) of the even-grid skirt quad at (qx, qy) is drawn; height(x, y, sink) is skirtHeight.
A quad wholly over the map goes under it by TerrainSkirt::SINK.  One reaching past it puts a corner on the
edge at the lowest sample round it, which keeps its two-cell chord under the odd sample between, and a corner
a cell in from the edge (the far edges of a map whose last sample is odd) on the line from its partner two
cells out down through that, at least 1 under it, so the cell over the map stays under the map's own ground
without the two fighting, and the chord crosses the edge half a unit under it at most. */
template <class Height>
static Real skirtCornerZ(const UnsignedByte *data, Int x, Int y, Int qx, Int qy, Int w, Int h, const Height &height)
{
	if (skirtQuadSunk(qx, qy, w, h))
		return height(x, y, TRUE);
	if (x < 0 || y < 0 || x > w-1 || y > h-1)
		return height(x, y, FALSE);
	const Int dx = (x < w-1 && qx+2 > w-1) ? 1 : 0, dy = (y < h-1 && qy+2 > h-1) ? 1 : 0;
	const Real edgeZ = skirtLowest(data, x+dx, y+dy, w, h);
	if (dx == 0 && dy == 0)
		return edgeZ;
	return min(2.0f*edgeZ - height(x+2*dx, y+2*dy, FALSE), edgeZ - 1.0f);
}

void BaseHeightMapRenderObjClass::freeSkirt(void)
{
	for (size_t i = 0; i < m_skirtChunks.size(); i++) {
		REF_PTR_RELEASE(m_skirtChunks[i].vertices);
		REF_PTR_RELEASE(m_skirtChunks[i].blendVertices);
	}
	m_skirtChunks.clear();
	m_skirtVisible.clear();
	m_skirtFadePending = FALSE;
	m_skirtShroudPending = FALSE;
	REF_PTR_RELEASE(m_skirtIndices);
	REF_PTR_RELEASE(m_skirtTexture);
	m_skirtStale = TRUE;
}

/// A vertex buffer holding these skirt vertices; NULL when the device would not lock it.
DX8VertexBufferClass *BaseHeightMapRenderObjClass::makeSkirtVertices(const std::vector<VERTEX_FORMAT> &verts)
{
	DX8VertexBufferClass *buffer = NEW_REF(DX8VertexBufferClass, (DX8_VERTEX_FORMAT, (Int)verts.size(), DX8VertexBufferClass::USAGE_DEFAULT));
	Bool written = FALSE;
	{
		DX8VertexBufferClass::WriteLockClass lock(buffer);
		VERTEX_FORMAT *dst = (VERTEX_FORMAT*)lock.Get_Vertex_Array();
		if (dst != NULL) {
			memcpy(dst, &verts[0], verts.size()*sizeof(VERTEX_FORMAT));
			written = TRUE;
		}
	}
	if (!written)
		REF_PTR_RELEASE(buffer);
	return buffer;
}

/// A shaded channel to an integer, as the light baked into the skirt has always rounded it.
static Int roundChannel(Real channel) { return REAL_TO_INT(channel); }

/** The skirt lit again after a light change (the day and night cycle moves the sun every few
seconds): the light buildSkirt bakes, from the normals and shades it kept, written over the chunks'
own vertices.  Building it all again for this took a third of a second every time. */
void BaseHeightMapRenderObjClass::relightSkirt(void)
{
	m_skirtRelight = FALSE;
	const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
	Vector3 lightRay[MAX_GLOBAL_LIGHTS];
	for (Int l = 0; l < TheGlobalData->m_numGlobalLights; l++) {
		const Coord3D *lightPos = &TheGlobalData->m_terrainLightPos[l];
		lightRay[l].Set(-lightPos->x, -lightPos->y, -lightPos->z);
	}
	std::vector<VERTEX_FORMAT> blendVerts;
	Int relit = 0;
	for (size_t c = 0; c < m_skirtChunks.size(); c++) {
		SkirtChunk &chunk = m_skirtChunks[c];
		std::vector<VERTEX_FORMAT> &verts = chunk.cpuVerts;
		if (verts.empty() || chunk.normals.size() != verts.size()
			|| (!chunk.shades.empty() && chunk.shades.size() != verts.size()*3)
			|| chunk.blendCorners.size() != (size_t)chunk.blendQuads*4) {
			buildSkirt();	// nothing kept to relight from
			return;
		}
		for (size_t i = 0; i < verts.size(); i++) {
			VERTEX_FORMAT v = verts[i];
			doTheLight(&v, lightRay, &chunk.normals[i], NULL, 0, FALSE);
			if (!chunk.shades.empty())
				v.diffuse = TerrainSkirt::shaded(v.diffuse, &chunk.shades[i*3], roundChannel);
			verts[i].diffuse = TerrainSkirt::relit(verts[i].diffuse, v.diffuse);
		}
		blendVerts.resize(chunk.blendCorners.size());
		for (size_t i = 0; i < chunk.blendCorners.size(); i++) {
			const SkirtChunk::BlendCorner &corner = chunk.blendCorners[i];
			VERTEX_FORMAT &laid = blendVerts[i];
			laid = verts[corner.source];
			laid.diffuse = TerrainSkirt::relit(corner.share, laid.diffuse);
			laid.u1 = laid.u2 = corner.u;
			laid.v1 = laid.v2 = corner.v;
		}
		DX8VertexBufferClass *vertices = makeSkirtVertices(verts);
		DX8VertexBufferClass *blendVertices = chunk.blendQuads > 0 ? makeSkirtVertices(blendVerts) : NULL;
		if (vertices == NULL || (chunk.blendQuads > 0 && blendVertices == NULL)) {
			REF_PTR_RELEASE(vertices);
			REF_PTR_RELEASE(blendVertices);
			buildSkirt();	// a device that went away: the build copes with it
			return;
		}
		REF_PTR_RELEASE(chunk.vertices);
		REF_PTR_RELEASE(chunk.blendVertices);
		chunk.vertices = vertices;
		chunk.blendVertices = blendVertices;
		relit += (Int)(verts.size() + blendVerts.size());
	}
	DEBUG_LOG(("TERRAIN SKIRT RELIT: %d vertices in %d chunks in %.1f ms\n", relit, (Int)m_skirtChunks.size(),
		std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started).count()));
}

Real BaseHeightMapRenderObjClass::skirtHeight(Int x, Int y, const SkirtEdge &edge, Bool sink)
{
	const Int w = m_map->getXExtent();
	const Int h = m_map->getYExtent();
	const UnsignedByte *data = m_map->getDataPtr();
	// every sample of the map, its edge included, is the map's own and sunk under it
	if (x >= 0 && y >= 0 && x <= w-1 && y <= h-1)
		return data[y*w + x]*MAP_HEIGHT_SCALE - (sink ? TerrainSkirt::SINK : 0.0f);
	const Int cx = x < 0 ? 0 : (x > w-1 ? w-1 : x);
	const Int cy = y < 0 ? 0 : (y > h-1 ? h-1 : y);
	const Real edgeZ = data[cy*w + cx]*MAP_HEIGHT_SCALE;
	const Real dx = (Real)(x - cx), dy = (Real)(y - cy);
	const Real outside = sqrtf(dx*dx + dy*dy)*MAP_XY_FACTOR;
	const Int ring = TerrainSkirt::ringIndex(cx, cy, w, h);
	if (ring < 0 || ring >= (Int)edge.blurred.size())
		return edgeZ;
	const Int border = m_map->getBorderSizeInline();
	const Int mirrorAt = TerrainSkirt::mirrorSample(y, h-1)*w + TerrainSkirt::mirrorSample(x, w-1);
	const Real mirrored = data[mirrorAt]*MAP_HEIGHT_SCALE;
	const Real dry = mirrorAt < (Int)edge.mirror.size() ? edge.mirror[mirrorAt] : mirrored;
	const Real worldX = (x - border)*MAP_XY_FACTOR, worldY = (y - border)*MAP_XY_FACTOR;
	const Real land = TerrainSkirt::height(edgeZ, mirrored, dry, edge.blurred[ring], edge.landMean, outside, worldX, worldY);
	Real z = land;
	// under a sea strip, all sea floor; beside one, land that goes down to the water and no further
	if (edge.water[ring] > INVALID_WATER_HEIGHT)
		z = TerrainSkirt::seaHeight(edgeZ, edge.blurred[ring], edge.water[ring], outside);
	else {
		const Real share = edge.seaShare[ring];
		Bool shored = FALSE;
#if !ZH_MODERN_WATER
		// No sea is drawn past the edge on this build (getSkirtSeaLevel), so ground going out from under the
		// edge's water climbs out of it to a shore straight away rather than lying dry below it.
		if (ring < (Int)edge.shore.size() && edge.shore[ring] > INVALID_WATER_HEIGHT) {
			const Real SHORE_RAMP = 2*MAP_XY_FACTOR;
			const Real shore = edge.shore[ring] + TerrainSkirt::SHORE_RISE;
			if (edgeZ < shore) {
				z = max(land, edgeZ + (shore - edgeZ)*TerrainSkirt::smooth(outside/SHORE_RAMP));
				shored = TRUE;
			}
		}
#endif
		if (!shored && share > 0.0f)
			z = TerrainSkirt::coastHeight(land, TerrainSkirt::seaHeight(edgeZ, edge.blurred[ring], edge.seaZ, outside), share, edge.seaZ);
	}
	// a river carried on past the edge digs its bed and banks out of whatever stands there
	for (size_t t = 0; t < edge.trails.size(); t++)
		if (edge.trails[t].water)
			z = TerrainSkirt::riverCarve(edge.trails[t], z, worldX, worldY);
	return z;
}

/** The trail nearest a skirt quad lays its own texture over it, its share at each corner as alpha: the
class of the map's cell as far across the trail's end as the quad lies from its line, a cell or more in
from the edge, laid in the map's own order like the band beside the edge.  So a river's banks and a road's
verge go on past the edge with it, and not the patch the mirror picked.  `keys` (the lower detail's small
texture) leaves out a class it does not hold. */
Int BaseHeightMapRenderObjClass::addSkirtTrailLayer(Int qx, Int qy, const SkirtEdge &edge, const std::vector<Int> *keys,
	WorldHeightMap::SkirtLayer *layers, float (*alpha)[4], Int layerCount)
{
	if (edge.trails.empty())
		return layerCount;
	const Int w = m_map->getXExtent(), h = m_map->getYExtent();
	const Int border = m_map->getBorderSizeInline();
	const Real cornerX[4] = { (Real)qx, (Real)(qx+2), (Real)(qx+2), (Real)qx };
	const Real cornerY[4] = { (Real)qy, (Real)qy, (Real)(qy+2), (Real)(qy+2) };
	Int best = -1;
	Real bestShare = 0.0f, shares[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
	for (size_t t = 0; t < edge.trails.size(); t++) {
		Real most = 0.0f, here[4];
		for (Int k = 0; k < 4; k++) {
			here[k] = TerrainSkirt::trailShare(edge.trails[t], (cornerX[k] - border)*MAP_XY_FACTOR, (cornerY[k] - border)*MAP_XY_FACTOR);
			most = max(most, here[k]);
		}
		if (most > bestShare) {
			bestShare = most;
			best = (Int)t;
			memcpy(shares, here, sizeof(here));
		}
	}
	if (best < 0)
		return layerCount;
	const TerrainSkirt::Trail &trail = edge.trails[best];
	float sourceX, sourceY;
	TerrainSkirt::trailSource(trail, (qx + 1 - border)*MAP_XY_FACTOR, (qy + 1 - border)*MAP_XY_FACTOR, &sourceX, &sourceY);
	// back along the trail onto the map, a cell in from its edge
	Int cellX = 0, cellY = 0;
	for (Int step = 0; step <= 40; step++) {
		cellX = REAL_TO_INT_FLOOR(sourceX/MAP_XY_FACTOR) + border;
		cellY = REAL_TO_INT_FLOOR(sourceY/MAP_XY_FACTOR) + border;
		if (cellX >= 1 && cellY >= 1 && cellX <= w-3 && cellY <= h-3)
			break;
		sourceX -= trail.dx*MAP_XY_FACTOR;
		sourceY -= trail.dy*MAP_XY_FACTOR;
	}
	WorldHeightMap::SkirtLayer layer;
	m_map->fillSkirtLayer(qx/2, qy/2, max(0, min(w-2, cellX)), max(0, min(h-2, cellY)), 0, &layer);
	if (layer.sourceTile < 0 || (keys && std::find(keys->begin(), keys->end(), layer.key) == keys->end()))
		return layerCount;
	const Int at = min(layerCount, TerrainSkirt::MOST_LAYERS - 1);	// over everything; the last gives way when full
	layers[at] = layer;
	for (Int k = 0; k < 4; k++)
		alpha[at][k] = shares[k];
	return at + 1;
}

void BaseHeightMapRenderObjClass::drawSkirtRoadShroud(void)
{
	if (!m_skirtShroudPending)
		return;
	m_skirtShroudPending = FALSE;
	drawSkirtShroudPass(FALSE);
	DX8Wrapper::Set_Texture(0, NULL);
	ShaderClass::Invalidate();
}

/** The border shroud over the skirt chunks drawSkirt drew this frame: the shroud texture's border
texel, which its clamp carries out over all of it. */
void BaseHeightMapRenderObjClass::drawSkirtShroudPass(Bool mirrored)
{
	TextureClass *shroudTexture = m_shroud ? m_shroud->getShroudTexture() : NULL;
	if (shroudTexture == NULL || m_skirtIndices == NULL || m_skirtVisible.empty())
		return;
	DX8Wrapper::Set_Transform(D3DTS_WORLD, Transform);	// the skirt's, as drawSkirt drew it
	W3DShaderManager::setTexture(0, shroudTexture);
	W3DShaderManager::setShader(W3DShaderManager::ST_SHROUD_TEXTURE, 0);
	if (mirrored) {	// the shroud installs its own culling; keep it on the base's faces
		DX8Wrapper::Apply_Render_State_Changes();
		DX8Wrapper::Set_DX8_Render_State(D3DRS_CULLMODE, D3DCULL_NONE);
	}
	DX8Wrapper::Set_Index_Buffer(m_skirtIndices, 0);
	for (size_t i = 0; i < m_skirtVisible.size(); i++) {
		const SkirtChunk &chunk = m_skirtChunks[m_skirtVisible[i]];
		DX8Wrapper::Set_Vertex_Buffer(chunk.vertices);
		DX8Wrapper::Draw_Triangles(0, chunk.quads*2, 0, chunk.quads*4);
	}
	W3DShaderManager::resetShader(W3DShaderManager::ST_SHROUD_TEXTURE);
}

Real BaseHeightMapRenderObjClass::getRoadHeight(Real x, Real y)
{
	if (m_map != NULL && m_skirtEdgeValid && m_map->getDataPtr() != NULL) {
		const Int w = m_map->getXExtent(), h = m_map->getYExtent();
		const Int border = m_map->getBorderSizeInline();
		const Real sx = x/MAP_XY_FACTOR + border, sy = y/MAP_XY_FACTOR + border;
		if (sx < 0.0f || sy < 0.0f || sx > (Real)(w-1) || sy > (Real)(h-1)) {
			// the even-grid quad buildSkirt lays here, whose corners its two triangles never rise over
			const Int qx = 2*(Int)floorf(sx*0.5f), qy = 2*(Int)floorf(sy*0.5f);
			Real highest = skirtHeight(qx, qy, m_skirtEdge, FALSE);
			highest = max(highest, skirtHeight(qx+2, qy, m_skirtEdge, FALSE));
			highest = max(highest, skirtHeight(qx, qy+2, m_skirtEdge, FALSE));
			return max(highest, skirtHeight(qx+2, qy+2, m_skirtEdge, FALSE));
		}
	}
	return getMaxCellHeight(x, y);
}

/** The skirt's vertices, every quad two cells a side on the map's even grid so each carries one
whole tile of the terrain texture.  It starts a cell inside the map, sunk under it there, and ends
where the fade has taken all its light; the light is the whole static light, sun included, baked
the way doTheLight bakes the tiles', and the fade multiplies it.  The full detail textures it from
the terrain atlas the tiles use; the lower detail, which never builds that atlas, from a small
texture of the edge's own classes. */
void BaseHeightMapRenderObjClass::buildSkirt(void)
{
	// A return on the way leaves no skirt until something marks it stale again (initHeightData, the
	// light, the sea past the edge, a device reset through ReAcquireResources): tried every frame, a
	// texture that could not be made was made again every frame.
	freeSkirt();
	m_skirtStale = FALSE;
	m_skirtRelight = FALSE;
	m_skirtEdgeValid = FALSE;
	if (m_map == NULL || m_map->getDataPtr() == NULL || m_map->getXExtent() < 4 || m_map->getYExtent() < 4)
		return;
	const Bool atlas = hasTerrainAtlas();
	if (atlas && m_map->getTerrainTexture() == NULL)	// lays the tiles out, which getSkirtTileUV reads
		return;

	const Int w = m_map->getXExtent();
	const Int h = m_map->getYExtent();
	const UnsignedByte *data = m_map->getDataPtr();
	const Int border = m_map->getBorderSizeInline();

	// The edge as one ring: blurred round the corners, the level of the sea the water draws past each
	// sample (its strips, WaterRenderObjClass::addSkirtSeas, asked SEA_PROBE cells out, from the render's own
	// copy of the water areas), the mean of its land alone and the highest sea.  Sea floor goes only
	// where those strips are, so none lies dry.  One mean over land and sea pulled a sea edge up into hills.
	SkirtEdge edge;
	const Int ringSize = TerrainSkirt::ringLength(w, h);
	std::vector<Real> ring(ringSize, 0.0f), sea(ringSize, 0.0f);
	edge.water.assign(ringSize, INVALID_WATER_HEIGHT);
	edge.shore.assign(ringSize, INVALID_WATER_HEIGHT);
	Real landSum = 0.0f;
	Int landCount = 0;
	edge.seaZ = 0.0f;
	for (Int y = 0; y < h; y++)
		for (Int x = 0; x < w; x += (y == 0 || y == h-1) ? 1 : w-1) {
			const Int i = TerrainSkirt::ringIndex(x, y, w, h);
			if (i < 0)
				continue;
			ring[i] = data[y*w + x]*MAP_HEIGHT_SCALE;
			Real waterZ = INVALID_WATER_HEIGHT;
			if (TheWaterRenderObj) {
				const Int step = TerrainSkirt::SEA_PROBE;
				const Int outX = x == 0 ? -step : (x == w-1 ? step : 0), outY = y == 0 ? -step : (y == h-1 ? step : 0);
				waterZ = TheWaterRenderObj->getSkirtSeaLevel((x + outX - border)*MAP_XY_FACTOR, (y + outY - border)*MAP_XY_FACTOR);
			}
			edge.water[i] = waterZ;
#if !ZH_MODERN_WATER
			if (TheWaterRenderObj) {	// the polygons, read here at build time on this build
				const Real playableX = (Real)((w - 1 - 2*border)*MAP_XY_FACTOR), playableY = (Real)((h - 1 - 2*border)*MAP_XY_FACTOR);
				const Real px = max(0.0f, min(playableX, (x - border)*MAP_XY_FACTOR));
				const Real py = max(0.0f, min(playableY, (y - border)*MAP_XY_FACTOR));
				edge.shore[i] = TheWaterRenderObj->getWaterHeight(px, py);
			}
#endif
			if (waterZ > INVALID_WATER_HEIGHT) {
				sea[i] = 1.0f;
				if (waterZ > edge.seaZ)
					edge.seaZ = waterZ;
			} else {
				landSum += ring[i];
				landCount++;
			}
		}
	edge.landMean = landCount > 0 ? landSum/(Real)landCount : edge.seaZ - TerrainSkirt::SEA_MARGIN;
	edge.blurred = TerrainSkirt::blurRing(ring);
	edge.seaShare = TerrainSkirt::blurRing(sea);
	// The heights the relief past the edge mirrors.  A lake or a river near the edge comes up to just
	// over its surface (SHORE_RISE, which a coast keeps off the water too), or its bed mirrored out would
	// lie dry where no water is drawn.  Only near enough the edge to be read.
	edge.mirror.resize(w*h);
	for (Int y = 0; y < h; y++)
		for (Int x = 0; x < w; x++) {
			Real z = data[y*w + x]*MAP_HEIGHT_SCALE;
			const Int fromEdge = min(min(x, w-1 - x), min(y, h-1 - y));
			if (TheWaterRenderObj && fromEdge <= TerrainSkirt::CARRY_CELLS) {
				const Real waterZ = TheWaterRenderObj->getDrawnWaterLevel((x - border)*MAP_XY_FACTOR, (y - border)*MAP_XY_FACTOR);
				if (waterZ > INVALID_WATER_HEIGHT)
					z = max(z, waterZ + TerrainSkirt::SHORE_RISE);
			}
			edge.mirror[y*w + x] = z;
		}
	// the rivers and roads that go on past the edge (TerrainSkirt::Trail)
	if (TheWaterRenderObj)
		edge.trails = TheWaterRenderObj->getSkirtRivers();
	if (m_roadBuffer)
		edge.trails.insert(edge.trails.end(), m_roadBuffer->m_edgeTrails.begin(), m_roadBuffer->m_edgeTrails.end());
	for (size_t t = 0; t < edge.trails.size(); t++)
		DEBUG_LOG(("TERRAIN SKIRT TRAIL: %s from %.0f,%.0f heading %.2f,%.2f, half width %.0f\n", edge.trails[t].water ? "river" : "road",
			edge.trails[t].x, edge.trails[t].y, edge.trails[t].dx, edge.trails[t].dy, edge.trails[t].halfWidth));
	m_skirtEdge = edge;
	m_skirtEdgeValid = TRUE;
	// A road carried past the edge lies on this ground (getRoadHeight), which it was laid before: again.
	if (m_roadBuffer && !m_roadBuffer->m_edgeTrails.empty()) {
		m_roadBuffer->preloadRoadsInVertexAndIndexBuffers();
		m_roadBuffer->m_updateBuffers = true;
		m_roadBuffer->m_relit = true;
	}

	// Without the atlas: the keys (texture classes) the skirt's tiles come from, laid into a small
	// texture at 32 pixels a tile, 16 a cell, twice what the lower detail gives a cell of the map.
	const Int FLAT_TILE_PIXELS = 32;
	std::vector<Int> keys;
	std::vector<ICoord2D> origins;
	Int flatSide = 1;
	if (!atlas) {
		const Int tileReach = TerrainSkirt::CELLS/2;
		for (Int t = -tileReach; t <= (w-1)/2 + tileReach; t++)
			for (Int s = -tileReach; s <= (h-1)/2 + tileReach; s++) {
				if (t > 0 && t < (w-1)/2 - 1 && s > 0 && s < (h-1)/2 - 1)
					continue;	// not within a tile of the edge, where the skirt's quads start
				WorldHeightMap::SkirtLayer layers[TerrainSkirt::MOST_LAYERS];
				float alpha[TerrainSkirt::MOST_LAYERS][4];
				const Int count = m_map->getSkirtLayers(t, s, layers, alpha);
				for (Int l = 0; l < count; l++)
					if (layers[l].sourceTile >= 0 && std::find(keys.begin(), keys.end(), layers[l].key) == keys.end())
						keys.push_back(layers[l].key);
			}
		TerrainTextureClass *flat = m_map->getSkirtFlatTexture(keys, FLAT_TILE_PIXELS, origins, &flatSide);
		if (flat == NULL)
			return;
		m_skirtTexture = flat;
	}

	Vector3 lightRay[MAX_GLOBAL_LIGHTS];
	for (Int l = 0; l < TheGlobalData->m_numGlobalLights; l++) {
		const Coord3D *lightPos = &TheGlobalData->m_terrainLightPos[l];
		lightRay[l].Set(-lightPos->x, -lightPos->y, -lightPos->z);
	}

	const Bool varied = sunPerPixelBaked();
	const Int reach = TerrainSkirt::CELLS;	// even, so the quads below start on the even grid
	const Int loX = -reach, loY = -reach;
	const Int hiX = w-1 + reach, hiY = h-1 + reach;
	std::vector<VERTEX_FORMAT> verts, blendVerts;
	std::vector<Vector3> normals;
	std::vector<float> shades;
	std::vector<SkirtChunk::BlendCorner> blendCorners;
	verts.reserve(SKIRT_CHUNK*SKIRT_CHUNK*4);
	blendVerts.reserve(SKIRT_CHUNK_QUADS*4);
	Int totalQuads = 0, totalBlendQuads = 0;

	auto height = [&](Int x, Int y, Bool sink) { return skirtHeight(x, y, edge, sink); };
	// a layer's corners in whichever texture the skirt draws from
	auto layerUV =[&](const WorldHeightMap::SkirtLayer &layer, float u[4], float v[4]) {
		if (atlas) {
			m_map->getSkirtLayerUV(layer, u, v);
			return;
		}
		float minU = 0.0f, minV = 0.0f, maxU = 0.0f, maxV = 0.0f;
		const size_t at = std::find(keys.begin(), keys.end(), layer.key) - keys.begin();
		if (layer.sourceTile >= 0 && at < keys.size()) {
			// the block's rows run down the texture as the tiles run up the world (updateSkirt)
			const Int width = m_map->getSkirtKeyWidth(layer.key);
			minU = (Real)(origins[at].x + layer.across*FLAT_TILE_PIXELS)/flatSide;
			minV = (Real)(origins[at].y + (width - 1 - layer.down)*FLAT_TILE_PIXELS)/flatSide;
			maxU = minU + (Real)FLAT_TILE_PIXELS/flatSide;
			maxV = minV + (Real)FLAT_TILE_PIXELS/flatSide;
		}
		for (Int k = 0; k < 4; k++) {
			u[k] = minU + layer.cornerS[k]*(maxU - minU);
			v[k] = maxV - layer.cornerT[k]*(maxV - minV);
		}
	};

	for (Int chunkY = loY; chunkY < hiY; chunkY += 2*SKIRT_CHUNK)
		for (Int chunkX = loX; chunkX < hiX; chunkX += 2*SKIRT_CHUNK) {
			verts.clear();
			blendVerts.clear();
			normals.clear();
			shades.clear();
			blendCorners.clear();
			Vector3 low(1.0e9f, 1.0e9f, 1.0e9f), high(-1.0e9f, -1.0e9f, -1.0e9f);
			for (Int qy = chunkY; qy < chunkY + 2*SKIRT_CHUNK && qy < hiY; qy += 2)
				for (Int qx = chunkX; qx < chunkX + 2*SKIRT_CHUNK && qx < hiX; qx += 2) {
					if (qx >= 1 && qx+2 <= w-2 && qy >= 1 && qy+2 <= h-2)
						continue;	// under the map, a cell or more from its edge
					const Int cornerX[4] = { qx, qx+2, qx+2, qx };
					const Int cornerY[4] = { qy, qy, qy+2, qy+2 };
					// square to the corners, all the rim's colour past the round reach, under the corner seas
					Real outside[4];
					for (Int k = 0; k < 4; k++) {
						const Int dx = cornerX[k] < 0 ? -cornerX[k] : (cornerX[k] > w-1 ? cornerX[k]-(w-1) : 0);
						const Int dy = cornerY[k] < 0 ? -cornerY[k] : (cornerY[k] > h-1 ? cornerY[k]-(h-1) : 0);
						outside[k] = sqrtf((Real)(dx*dx + dy*dy))*MAP_XY_FACTOR;
					}
					WorldHeightMap::SkirtLayer layers[TerrainSkirt::MOST_LAYERS];
					float alpha[TerrainSkirt::MOST_LAYERS][4];
					Int layerCount = m_map->getSkirtLayers(qx/2, qy/2, layers, alpha);
					if (!skirtQuadSunk(qx, qy, w, h))
						layerCount = addSkirtTrailLayer(qx, qy, edge, atlas ? NULL : &keys, layers, alpha, layerCount);
					float cornerU[4], cornerV[4];
					layerUV(layers[0], cornerU, cornerV);
					VERTEX_FORMAT lit[4];
					for (Int k = 0; k < 4; k++) {
						const Int x = cornerX[k], y = cornerY[k];
						VERTEX_FORMAT v;
						v.x = (x - border)*MAP_XY_FACTOR;
						v.y = (y - border)*MAP_XY_FACTOR;
						v.z = skirtCornerZ(data, x, y, qx, qy, w, h, height);
						const Vector3 l2r(2*MAP_XY_FACTOR, 0, skirtHeight(x+1, y, edge, FALSE) - skirtHeight(x-1, y, edge, FALSE));
						const Vector3 n2f(0, 2*MAP_XY_FACTOR, skirtHeight(x, y+1, edge, FALSE) - skirtHeight(x, y-1, edge, FALSE));
						Vector3 normal;
						Vector3::Normalized_Cross_Product(l2r, n2f, &normal);
						doTheLight(&v, lightRay, &normal, NULL, 0, FALSE);
						normals.push_back(normal);
						if (varied) {	// the shade the map's own pixels take beside it (TerrainSkirt::variation)
							float shade[3];
							TerrainSkirt::variation(v.x, v.y, shade);
							shades.insert(shades.end(), shade, shade + 3);
							v.diffuse = TerrainSkirt::shaded(v.diffuse, shade, roundChannel);
						}
						lit[k] = v;
						// the alpha is how far into the horizon's colour drawSkirt's fade pass takes it
						const Real keep = TerrainSkirt::fade(outside[k]);
						v.diffuse = (v.diffuse & 0x00ffffff) | ((UnsignedInt)REAL_TO_INT((1.0f - keep)*255.0f) << 24);
						// one texture: the second stage reads the same texel at no blend
						v.u1 = v.u2 = cornerU[k];
						v.v1 = v.v2 = cornerV[k];
						verts.push_back(v);
						low.Update_Min(Vector3(v.x, v.y, v.z));
						high.Update_Max(Vector3(v.x, v.y, v.z));
					}
					// the layers laid over it where patches meet, in order: the same light, their share for alpha
					for (Int l = 1; l < layerCount; l++) {
						if (layers[l].sourceTile < 0)
							continue;
						float overU[4], overV[4];
						layerUV(layers[l], overU, overV);
						for (Int k = 0; k < 4; k++) {
							VERTEX_FORMAT laid = lit[k];
							laid.diffuse = (lit[k].diffuse & 0x00ffffff) | ((UnsignedInt)REAL_TO_INT(alpha[l][k]*255.0f) << 24);
							laid.u1 = laid.u2 = overU[k];
							laid.v1 = laid.v2 = overV[k];
							blendVerts.push_back(laid);
							const SkirtChunk::BlendCorner corner = { (Int)verts.size() - 4 + k, overU[k], overV[k], laid.diffuse & 0xff000000 };
							blendCorners.push_back(corner);	// on this quad's corner k
						}
					}
				}
			if (verts.empty())
				continue;
			SkirtChunk chunk;
			chunk.quads = (Int)verts.size()/4;
			chunk.blendQuads = (Int)blendVerts.size()/4;
			chunk.low = low - Vector3(1.0f, 1.0f, 1.0f);
			chunk.high = high + Vector3(1.0f, 1.0f, 1.0f);
			chunk.vertices = makeSkirtVertices(verts);
			chunk.blendVertices = chunk.blendQuads > 0 ? makeSkirtVertices(blendVerts) : NULL;
			chunk.cpuVerts = verts;
			chunk.normals = normals;
			chunk.shades = shades;
			chunk.blendCorners = blendCorners;
			if (chunk.vertices == NULL || (chunk.blendQuads > 0 && chunk.blendVertices == NULL)) {
				// a device that went away; its reset marks the skirt stale
				REF_PTR_RELEASE(chunk.vertices);
				REF_PTR_RELEASE(chunk.blendVertices);
				freeSkirt();
				m_skirtStale = FALSE;
				return;
			}
			m_skirtChunks.push_back(chunk);
			totalQuads += chunk.quads;
			totalBlendQuads += chunk.blendQuads;
		}

	m_skirtIndices = NEW_REF(DX8IndexBufferClass, (SKIRT_CHUNK_QUADS*6));
	{
		DX8IndexBufferClass::WriteLockClass lock(m_skirtIndices);
		UnsignedShort *ib = lock.Get_Index_Array();
		if (ib == NULL) {
			freeSkirt();
			m_skirtStale = FALSE;
			return;
		}
		// cut as the tiles cut an unflipped cell (allocateTileBuffers)
		for (Int i = 0; i < SKIRT_CHUNK_QUADS*4; i += 4) {
			ib[0] = i;	ib[1] = i+2;	ib[2] = i+3;
			ib[3] = i;	ib[4] = i+1;	ib[5] = i+2;
			ib += 6;
		}
	}
	DEBUG_LOG(("TERRAIN SKIRT: %d quads in %d chunks, %d blended where patches meet, %d cells past the edge\n",
		totalQuads, (Int)m_skirtChunks.size(), totalBlendQuads, reach));
}

//=============================================================================
// The skirt's scenery: woods, brush, rocks and crags past the map's edge (TerrainSkirt.h says where)
//=============================================================================

/// The skirt's ground as it is drawn: the even-grid quad round (x, y), cut as the index buffer cuts it.
Real BaseHeightMapRenderObjClass::skirtGroundAt(Real x, Real y)
{
	const Int border = m_map->getBorderSizeInline();
	const Real sx = x/MAP_XY_FACTOR + border, sy = y/MAP_XY_FACTOR + border;
	const Int qx = 2*(Int)floorf(sx*0.5f), qy = 2*(Int)floorf(sy*0.5f);
	const Real u = (sx - qx)*0.5f, v = (sy - qy)*0.5f;
	const Int w = m_map->getXExtent(), h = m_map->getYExtent();
	const UnsignedByte *data = m_map->getDataPtr();
	// as buildSkirt lays the quad's corners
	auto height = [&](Int cx, Int cy, Bool sink) { return skirtHeight(cx, cy, m_skirtEdge, sink); };
	auto corner = [&](Int cx, Int cy) { return skirtCornerZ(data, cx, cy, qx, qy, w, h, height); };
	const Real z0 = corner(qx, qy);
	const Real z2 = corner(qx+2, qy+2);
	if (v > u) {
		const Real z3 = corner(qx, qy+2);
		return z0 + u*(z2 - z3) + v*(z3 - z0);
	}
	const Real z1 = corner(qx+2, qy);
	return z0 + u*(z1 - z0) + v*(z2 - z1);
}

namespace
{
	enum SceneryRole { SCENERY_TREE, SCENERY_BUSH, SCENERY_ROCK, SCENERY_ROLES };

	/// One thing the skirt can stand: a batched tree type, or a model drawn as a prop (a palm, a rock).
	struct SceneryKind
	{
		const W3DTreeDrawModuleData *tree;	///< NULL for a prop
		AsciiString model;
		Real scale;		///< the template's own
		Real weight;	///< how much of it the map places, more near its edge
		Real radius;	///< a prop's at scale one
	};

	/// What a batched tree is out there: brush, a tree, or -1 for what never stands alone (stumps, burnt, vines).
	Int treeRole(const AsciiString &model)
	{
		const char *name = model.str();
		if (FoliagePlacement::nameHas(name, "stump") || FoliagePlacement::nameHas(name, "burn") || FoliagePlacement::nameHas(name, "vine"))
			return -1;
		if (FoliagePlacement::nameHas(name, "bush") || FoliagePlacement::nameHas(name, "dsrt") || FoliagePlacement::nameHas(name, "tmbweed")
			|| FoliagePlacement::nameHas(name, "prkly") || FoliagePlacement::nameHas(name, "hedge"))
			return SCENERY_BUSH;
		return SCENERY_TREE;
	}

	void addKind(std::vector<SceneryKind> &kinds, const W3DTreeDrawModuleData *tree, const AsciiString &model, Real scale, Real weight)
	{
		for (size_t k = 0; k < kinds.size(); k++)
			if (kinds[k].tree == tree && (tree != NULL || kinds[k].model.compareNoCase(model) == 0)) {
				kinds[k].weight += weight;
				return;
			}
		SceneryKind kind;
		kind.tree = tree;
		kind.model = model;
		kind.scale = scale > 0.0f ? scale : 1.0f;
		kind.weight = weight;
		kind.radius = 0.0f;
		kinds.push_back(kind);
	}

	/// What a template draws: its batched tree, or the model its default state draws (snow and night as the map's props take them).
	Bool templateScenery(const ThingTemplate *tmpl, const W3DTreeDrawModuleData **tree, AsciiString *model)
	{
		const ModuleInfo &info = tmpl->getDrawModuleInfo();
		for (Int i = 0; i < info.getCount(); i++) {
			const ModuleData *data = info.getNthData(i);
			if (data == NULL)
				continue;
			if (const W3DTreeDrawModuleData *treeData = data->getAsW3DTreeDrawModuleData()) {
				*tree = treeData;
				*model = treeData->m_modelName;
				return TRUE;
			}
			if (const W3DModelDrawModuleData *modelData = data->getAsW3DModelDrawModuleData()) {
				ModelConditionFlags state;
				state.clear();
				if (TheGlobalData->m_weather == WEATHER_SNOWY)
					state.set(MODELCONDITION_SNOW);
				if (TheGlobalData->m_timeOfDay == TIME_OF_DAY_NIGHT)
					state.set(MODELCONDITION_NIGHT);
				*tree = NULL;
				*model = modelData->getBestModelNameForWB(state);
				return model->isNotEmpty();
			}
		}
		return FALSE;
	}

	/// A rock a map places: an immobile thing, not a structure or a plant, its name a rock's.
	Bool rockTemplate(const ThingTemplate *tmpl)
	{
		if (!tmpl->isKindOf(KINDOF_IMMOBILE) || tmpl->isKindOf(KINDOF_STRUCTURE) || tmpl->isKindOf(KINDOF_SHRUBBERY))
			return FALSE;
		const char *name = tmpl->getName().str();
		return FoliagePlacement::nameHas(name, "rock") || FoliagePlacement::nameHas(name, "boulder");
	}

	enum SceneryTheme { THEME_TEMPERATE, THEME_SNOW, THEME_DESERT };

	/** What the skirt grows when the map places none of it itself, by the edge's ground.  Template names
		out of NatureProp.ini; one that is missing is passed over. */
	const char *const *themeTemplates(SceneryTheme theme, Int role)
	{
		static const char *const snowTrees[] = { "TreeFir06Snow", "TreeFir07Snow", "TreeFir08Snow", "TreeSpruce03Snow", "TreePineSnow", NULL };
		static const char *const snowBushes[] = { "Bush12Snow", "Bush13Snow", NULL };
		static const char *const snowRocks[] = { "RockClusterSmallSnow01", "RockClusterMediumSnow01", "RockClusterLargeSnow01", NULL };
		static const char *const desertTrees[] = { "TreePalm1", "TreePalm2", "DesertShrub08", "DesertShrub10", NULL };
		static const char *const desertBushes[] = { "DesertShrub01", "DesertShrub04", "DesertShrub05", NULL };
		static const char *const desertRocks[] = { "Rocks1Brown", "Rocks2Brown", "Rocks3Brown", "RockClusterMedium01", NULL };
		static const char *const temperateTrees[] = { "TreeSpruce03", "TreeFir01", "TreeOak01", "TreeMaple03", "TreeBirch01", NULL };
		static const char *const temperateBushes[] = { "Bush02", "Bush05", NULL };
		static const char *const temperateRocks[] = { "RockClusterSmall01", "RockClusterMedium01", "RockClusterLarge01", "RocksG01", NULL };
		if (theme == THEME_SNOW)
			return role == SCENERY_TREE ? snowTrees : (role == SCENERY_BUSH ? snowBushes : snowRocks);
		if (theme == THEME_DESERT)
			return role == SCENERY_TREE ? desertTrees : (role == SCENERY_BUSH ? desertBushes : desertRocks);
		return role == SCENERY_TREE ? temperateTrees : (role == SCENERY_BUSH ? temperateBushes : temperateRocks);
	}

	/// One thing placed, before the caps take the nearest first.
	struct ScenerySpot
	{
		Real rank;
		Int role, kind;
		Bool crag;
		Real x, y, z, yaw, scale;
		Int sway;
	};
}

/** The scenery on the skirt.  What stands there is what the map itself grows: its batched trees and the
palms and rocks it places, each counted four times near the heightmap's edge, and only where it places
none of a kind the set its edge's ground calls for (snow, desert, temperate).  Where it stands is
TerrainSkirt's: woods and their brush by a slow noise, rocks where another is high, big crags further
out, none on the sea and less with the fade.  The trees and brush go to m_skirtTrees, drawn whole; the
props (the palms, the rocks and crags) to m_skirtProps.  Nearest the edge first until the caps. */
void BaseHeightMapRenderObjClass::buildSkirtScenery(void)
{
	m_skirtSceneryStale = FALSE;
	m_skirtTrees->clearAllTrees();
	m_skirtProps->clearAllProps();
	if (m_map == NULL || !m_skirtEdgeValid || m_treeBuffer == NULL)
		return;
	// ponytail: ZH_SKIRT_SCENERY=0 in the environment leaves it out, for a frame time A/B on one exe;
	// an option in the menu if players ask to turn it off
	const char *wanted = getenv("ZH_SKIRT_SCENERY");
	if (wanted != NULL && wanted[0] == '0')
		return;
	const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();

	const Int w = m_map->getXExtent();
	const Int h = m_map->getYExtent();
	const Int border = m_map->getBorderSizeInline();
	const Real lowX = -border*MAP_XY_FACTOR, highX = (w - 1 - border)*MAP_XY_FACTOR;
	const Real lowY = -border*MAP_XY_FACTOR, highY = (h - 1 - border)*MAP_XY_FACTOR;
	const Real EDGE_NEAR = border*MAP_XY_FACTOR + 400.0f;	// the border strip and the playable map's rim
	const Real EDGE_WEIGHT = 4.0f;
	auto nearWeight = [&](Real x, Real y) -> Real {
		const Real d = min(min(x - lowX, highX - x), min(y - lowY, highY - y));
		return d < EDGE_NEAR ? EDGE_WEIGHT : 1.0f;
	};

	std::vector<SceneryKind> kinds[SCENERY_ROLES];
	for (Int i = 0; i < m_treeBuffer->getNumTrees(); i++) {
		Vector3 at;
		const W3DTreeDrawModuleData *data = m_treeBuffer->getTreeData(i, &at);
		if (data == NULL)
			continue;
		const Int role = treeRole(data->m_modelName);
		if (role >= 0)
			addKind(kinds[role], data, data->m_modelName, 1.0f, nearWeight(at.X, at.Y));
	}
	for (MapObject *obj = MapObject::getFirstMapObject(); obj; obj = obj->getNext()) {
		const ThingTemplate *tmpl = obj->getThingTemplate();
		if (tmpl == NULL || tmpl->isKindOf(KINDOF_OPTIMIZED_TREE))
			continue;	// a batched tree is the tree buffer's, counted above
		const W3DTreeDrawModuleData *tree = NULL;
		AsciiString model;
		if (!templateScenery(tmpl, &tree, &model) || tree != NULL)
			continue;	// a tree drawn by W3DTreeDraw went into the tree buffer as well
		const Real weight = nearWeight(obj->getLocation()->x, obj->getLocation()->y);
		if (tmpl->isKindOf(KINDOF_SHRUBBERY) && !tmpl->isKindOf(KINDOF_STRUCTURE))
			addKind(kinds[SCENERY_TREE], NULL, model, tmpl->getAssetScale(), weight);
		else if (rockTemplate(tmpl))
			addKind(kinds[SCENERY_ROCK], NULL, model, tmpl->getAssetScale(), weight);
	}

	// the edge's ground, for what the map places none of
	Int snow = 0, desert = 0, other = 0;
	for (Int y = 0; y < h; y += 3)
		for (Int x = 0; x < w; x += (y == 0 || y + 3 >= h) ? 3 : max(1, w - 1)) {
			const AsciiString name = m_map->getTerrainNameAt((x - border)*MAP_XY_FACTOR, (y - border)*MAP_XY_FACTOR);
			TerrainType *terrain = TheTerrainTypes ? TheTerrainTypes->findTerrain(name) : NULL;
			const TerrainClass cls = terrain ? terrain->getClass() : TERRAIN_NONE;
			if (cls == TERRAIN_SNOW_1 || cls == TERRAIN_SNOW_2 || cls == TERRAIN_SNOW_3 || cls == TERRAIN_RUGGED_SNOW
				|| cls == TERRAIN_FLAT_SNOW || FoliagePlacement::nameHas(name.str(), "snow"))
				snow++;
			else if (cls == TERRAIN_DESERT_1 || cls == TERRAIN_DESERT_2 || cls == TERRAIN_DESERT_3 || cls == TERRAIN_SAND
				|| cls == TERRAIN_LIVE_DESERT || cls == TERRAIN_DRY_DESERT || cls == TERRAIN_ACCENT_SAND
				|| cls == TERRAIN_TROPICAL_BEACH || FoliagePlacement::nameHas(name.str(), "desert") || FoliagePlacement::nameHas(name.str(), "sand"))
				desert++;
			else
				other++;
		}
	const SceneryTheme theme = (snow >= desert && snow >= other) ? THEME_SNOW : (desert >= other ? THEME_DESERT : THEME_TEMPERATE);
	const Bool ownTrees = !kinds[SCENERY_TREE].empty() || !kinds[SCENERY_BUSH].empty();
	const Bool ownRocks = !kinds[SCENERY_ROCK].empty();
	for (Int role = 0; role < SCENERY_ROLES; role++) {
		if (role == SCENERY_ROCK ? ownRocks : ownTrees)
			continue;
		for (const char *const *name = themeTemplates(theme, role); *name; name++) {
			const ThingTemplate *tmpl = TheThingFactory ? TheThingFactory->findTemplate(AsciiString(*name), FALSE) : NULL;
			const W3DTreeDrawModuleData *tree = NULL;
			AsciiString model;
			if (tmpl && templateScenery(tmpl, &tree, &model))
				addKind(kinds[role], tree, model, tree ? 1.0f : tmpl->getAssetScale(), 1.0f);
		}
	}
	// the props' sizes, loading their types; a model that will not load goes
	Real largest = 0.0f;
	for (Int role = 0; role < SCENERY_ROLES; role++)
		for (size_t k = 0; k < kinds[role].size(); ) {
			SceneryKind &kind = kinds[role][k];
			if (kind.tree == NULL) {
				kind.radius = m_skirtProps->getPropRadius(kind.model);
				if (kind.radius <= 0.0f) {
					kinds[role].erase(kinds[role].begin() + k);
					continue;
				}
				if (role == SCENERY_ROCK)
					largest = max(largest, kind.radius*kind.scale);
			}
			k++;
		}
	// the crags are the biggest of the rocks, blown up
	std::vector<SceneryKind> crags;
	for (size_t k = 0; k < kinds[SCENERY_ROCK].size(); k++)
		if (kinds[SCENERY_ROCK][k].radius*kinds[SCENERY_ROCK][k].scale >= 0.6f*largest)
			crags.push_back(kinds[SCENERY_ROCK][k]);

	std::vector<Real> weights[SCENERY_ROLES], cragWeights;
	for (Int role = 0; role < SCENERY_ROLES; role++)
		for (size_t k = 0; k < kinds[role].size(); k++)
			weights[role].push_back(kinds[role][k].weight);
	for (size_t k = 0; k < crags.size(); k++)
		cragWeights.push_back(crags[k].weight);

	auto outsideOf = [&](Real x, Real y) -> Real {
		const Real dx = x < lowX ? lowX - x : (x > highX ? x - highX : 0.0f);
		const Real dy = y < lowY ? lowY - y : (y > highY ? y - highY : 0.0f);
		return sqrtf(dx*dx + dy*dy);
	};
	// dry, level enough ground: no sea strip within reach of it, and no steeper than a tree takes
	const Real SEA_CLEAR = 14.0f, SLOPE_PROBE = 8.0f, MOST_SLOPE = 0.6f;
	auto standOn = [&](Real x, Real y, Real *z) -> Bool {
		for (size_t t = 0; t < m_skirtEdge.trails.size(); t++)	// off a river or a road carried past the edge
			if (TerrainSkirt::trailDistance(m_skirtEdge.trails[t], x, y) < m_skirtEdge.trails[t].halfWidth + TerrainSkirt::TRAIL_CLEAR)
				return FALSE;
		*z = skirtGroundAt(x, y);
		if (TheWaterRenderObj) {
			const Real probe[5][2] = { {0, 0}, {SEA_CLEAR, 0}, {-SEA_CLEAR, 0}, {0, SEA_CLEAR}, {0, -SEA_CLEAR} };
			for (Int p = 0; p < 5; p++) {
				const Real level = TheWaterRenderObj->getSkirtSeaLevel(x + probe[p][0], y + probe[p][1]);
				if (level > INVALID_WATER_HEIGHT && level > *z - 4.0f)
					return FALSE;
			}
		}
		const Real dzx = skirtGroundAt(x + SLOPE_PROBE, y) - skirtGroundAt(x - SLOPE_PROBE, y);
		const Real dzy = skirtGroundAt(x, y + SLOPE_PROBE) - skirtGroundAt(x, y - SLOPE_PROBE);
		return dzx*dzx + dzy*dzy <= (MOST_SLOPE*2*SLOPE_PROBE)*(MOST_SLOPE*2*SLOPE_PROBE);
	};

	std::vector<ScenerySpot> spots;
	const Real steps[3] = { TerrainSkirt::TREE_STEP, TerrainSkirt::ROCK_STEP, TerrainSkirt::CRAG_STEP };
	for (Int pass = 0; pass < 3; pass++) {
		const Real step = steps[pass];
		const Int i0 = (Int)floorf((lowX - TerrainSkirt::SCENERY_FAR)/step), i1 = (Int)ceilf((highX + TerrainSkirt::SCENERY_FAR)/step);
		const Int j0 = (Int)floorf((lowY - TerrainSkirt::SCENERY_FAR)/step), j1 = (Int)ceilf((highY + TerrainSkirt::SCENERY_FAR)/step);
		for (Int j = j0; j <= j1; j++)
			for (Int i = i0; i <= i1; i++) {
				const TerrainSkirt::ScenerySite site = TerrainSkirt::scenerySite(i, j, step, pass + 1);
				const Real outside = outsideOf(site.x, site.y);
				if (outside <= TerrainSkirt::SCENERY_NEAR || outside >= TerrainSkirt::SCENERY_FAR)
					continue;
				ScenerySpot spot;
				spot.crag = FALSE;
				if (pass == 0) {
					const TerrainSkirt::Growth growth = TerrainSkirt::growth(site.x, site.y, outside, site.u);
					if (growth == TerrainSkirt::GROWTH_NONE)
						continue;
					spot.role = growth == TerrainSkirt::GROWTH_TREE ? SCENERY_TREE : SCENERY_BUSH;
				} else if (pass == 1) {
					if (!TerrainSkirt::rockAt(site.x, site.y, outside, site.u))
						continue;
					spot.role = SCENERY_ROCK;
				} else {
					if (!TerrainSkirt::cragAt(site.x, site.y, outside, site.u))
						continue;
					spot.role = SCENERY_ROCK;
					spot.crag = TRUE;
				}
				const std::vector<Real> &pick = spot.crag ? cragWeights : weights[spot.role];
				spot.kind = pick.empty() ? -1 : TerrainSkirt::pickKind(&pick[0], (Int)pick.size(), site.x, site.y, site.u);
				if (spot.kind < 0 || !standOn(site.x, site.y, &spot.z))
					continue;
				const SceneryKind &kind = spot.crag ? crags[spot.kind] : kinds[spot.role][spot.kind];
				spot.x = site.x;
				spot.y = site.y;
				spot.yaw = site.yaw;
				spot.sway = (Int)(site.rank*1000.0f);
				spot.rank = outside + 400.0f*site.rank;
				if (spot.crag) {
					// 45 to 110 units across the middle, whatever the model's own size
					spot.scale = min(8.0f, (45.0f + 65.0f*site.size)/max(1.0f, kind.radius));
					spot.z -= 0.25f*kind.radius*spot.scale;
				} else if (spot.role == SCENERY_ROCK) {
					spot.scale = kind.scale*(0.8f + 0.9f*site.size);
					spot.z -= 0.15f*kind.radius*spot.scale;
				} else if (spot.role == SCENERY_TREE) {
					// a little taller further out, so a stand still reads from the map
					spot.scale = kind.scale*(0.8f + 0.45f*site.size)*(1.0f + 0.25f*TerrainSkirt::smooth(outside/900.0f));
					spot.z -= 0.5f;
				} else {
					spot.scale = kind.scale*(0.7f + 0.6f*site.size);
					spot.z -= 0.3f;
				}
				spots.push_back(spot);
			}
	}
	std::sort(spots.begin(), spots.end(), [](const ScenerySpot &a, const ScenerySpot &b) {
		if (a.rank != b.rank) return a.rank < b.rank;
		if (a.y != b.y) return a.y < b.y;
		return a.x < b.x;
	});

	// ponytail: the props are a render object each; raise the caps once a frame measures room for more
	const Int MOST_MODEL_TREES = 350, MOST_ROCKS = 600, MOST_CRAGS = 160;
	Int trees = 0, bushes = 0, modelTrees = 0, rocks = 0, cragCount = 0, dropped = 0;
	for (size_t n = 0; n < spots.size(); n++) {
		const ScenerySpot &spot = spots[n];
		const SceneryKind &kind = spot.crag ? crags[spot.kind] : kinds[spot.role][spot.kind];
		Coord3D at;
		at.set(spot.x, spot.y, spot.z);
		if (kind.tree != NULL) {
			if (m_skirtTrees->addSceneryTree(at, spot.scale, spot.yaw, spot.sway, kind.tree))
				(spot.role == SCENERY_TREE ? trees : bushes)++;
			else
				dropped++;
			continue;
		}
		Int &count = spot.crag ? cragCount : (spot.role == SCENERY_ROCK ? rocks : modelTrees);
		const Int most = spot.crag ? MOST_CRAGS : (spot.role == SCENERY_ROCK ? MOST_ROCKS : MOST_MODEL_TREES);
		if (count < most && m_skirtProps->addSceneryProp(at, spot.yaw, spot.scale, kind.model))
			count++;
		else
			dropped++;
	}
	static const char *const themeNames[] = { "temperate", "snow", "desert" };
	const Int ms = (Int)std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - started).count();
	DEBUG_LOG(("SKIRT SCENERY: %d trees, %d bushes, %d model trees, %d rocks, %d crags, %d past the caps; kinds %d/%d/%d (%s, %s), %s edge, %d ms\n",
		trees, bushes, modelTrees, rocks, cragCount, dropped, (Int)kinds[SCENERY_TREE].size(), (Int)kinds[SCENERY_BUSH].size(),
		(Int)kinds[SCENERY_ROCK].size(), ownTrees ? "own plants" : "edge's plants", ownRocks ? "own rocks" : "edge's rocks", themeNames[theme], ms));
	for (Int role = 0; role < SCENERY_ROLES; role++)
		for (size_t k = 0; k < kinds[role].size(); k++)
			DEBUG_LOG(("SKIRT SCENERY kind %d %s weight %.0f%s\n", role, kinds[role][k].model.str(), kinds[role][k].weight,
				kinds[role][k].tree ? "" : " (prop)"));
}

void BaseHeightMapRenderObjClass::drawSkirtProps(RenderInfoClass &rinfo)
{
	if (m_skirtProps)
		m_skirtProps->drawProps(rinfo);
}

/** The horizon's colour the skirt's rim fades into, under the border's shroud as drawSkirt's shroud
pass leaves it: black where a script shrouds the border, the whole horizon where it clears it.  No map,
no skirt, and black as the clear always was. */
Vector3 BaseHeightMapRenderObjClass::getSkirtRimColour(void)
{
	if (m_map == NULL)
		return Vector3(0.0f, 0.0f, 0.0f);
	float horizon[3];
	W3DShaderManager::getHorizonColour(horizon);
	const Real light = (m_skirtShrouded && m_shroud) ? m_shroud->getBorderShroudLevel()/255.0f : 1.0f;
	return Vector3(horizon[0]*light, horizon[1]*light, horizon[2]*light);
}

void BaseHeightMapRenderObjClass::drawSkirt(RenderInfoClass &rinfo)
{
	// Into Modern's coloured mirror both sides, as the tiles go (a coast's skirt shows in the water);
	// never into Classic's, which leaves the ground out.
	const Bool modernFullMirror = TheWaterRenderObj && TheWaterRenderObj->isModernFullMirror();
	m_skirtFadePending = FALSE;
	m_skirtShroudPending = FALSE;
	if (m_map == NULL || m_disableTextures || Is_Hidden() || (ShaderClass::Is_Backface_Culling_Inverted() && !modernFullMirror))
		return;
	// from here the fade owes at least the void's colour, whatever of the skirt is in view
	m_skirtVisible.clear();
	m_skirtFadeMirrored = modernFullMirror;
	m_skirtFadePending = TRUE;
	if (!modernFullMirror)
		m_skirtBackdropPending = TRUE;
	if (m_skirtStale || (m_skirtRelight && (m_skirtChunks.empty() || m_skirtIndices == NULL)))
		buildSkirt();
	else if (m_skirtRelight)
		relightSkirt();
	if (m_skirtChunks.empty() || m_skirtIndices == NULL)
		return;
	TextureClass *texture = hasTerrainAtlas() ? m_map->getTerrainTexture() : m_skirtTexture;
	if (texture == NULL)
		return;

	const FrustumClass &frustum = rinfo.Camera.Get_Frustum();
	std::vector<Int> &visible = m_skirtVisible;
	visible.clear();
	for (size_t i = 0; i < m_skirtChunks.size(); i++) {
		AABoxClass box;
		box.Init(MinMaxAABoxClass(m_skirtChunks[i].low, m_skirtChunks[i].high));
		if (CollisionMath::Overlap_Test(frustum, box) != CollisionMath::OUTSIDE)
			visible.push_back((Int)i);
	}
	if (visible.empty())
		return;

	// the ground's own base program, the cloud and light maps included, as HeightMapRenderObjClass::Render picks it
	const Bool doCloud = TheGlobalData->m_useCloudMap && TheGlobalData->m_timeOfDay != TIME_OF_DAY_NIGHT;
	W3DShaderManager::ShaderTypes st = W3DShaderManager::ST_TERRAIN_BASE;
	if (TheGlobalData->m_useLightMap && doCloud)
		st = W3DShaderManager::ST_TERRAIN_BASE_NOISE12;
	else if (TheGlobalData->m_useLightMap)
		st = W3DShaderManager::ST_TERRAIN_BASE_NOISE2;
	else if (doCloud)
		st = W3DShaderManager::ST_TERRAIN_BASE_NOISE1;

	DX8Wrapper::Set_Transform(D3DTS_WORLD, Transform);	// the ground's, so what draws after it finds it as it was
	DX8Wrapper::Set_Material(m_vertexMaterialClass);
	// the frame's alpha stays the clear's deep-water opacity under the sea drawn over the skirt, as the tiles leave it
	if (DX8Wrapper::getBackBufferFormat() == WW3D_FORMAT_A8R8G8B8)
		DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_RED);
	ShaderClass skirtShader(m_shaderClass);
	if (modernFullMirror)
		skirtShader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
	DX8Wrapper::Set_Shader(skirtShader);
	W3DShaderManager::setTexture(0, texture);
	W3DShaderManager::setTexture(1, texture);
	W3DShaderManager::setTexture(2, m_stageTwoTexture);
	W3DShaderManager::setTexture(3, m_stageThreeTexture);
	DX8Wrapper::Set_Index_Buffer(m_skirtIndices, 0);

	const Int passes = W3DShaderManager::getShaderPasses(st);
	for (Int pass = 0; pass < passes; pass++) {
		W3DShaderManager::setShader(st, pass);
		for (size_t i = 0; i < visible.size(); i++) {
			const SkirtChunk &chunk = m_skirtChunks[visible[i]];
			DX8Wrapper::Set_Vertex_Buffer(chunk.vertices);
			DX8Wrapper::Draw_Triangles(0, chunk.quads*2, 0, chunk.quads*4);
		}
	}
	if (passes > 0)
		W3DShaderManager::resetShader(st);

	// Where two patches meet, the second laid over the first by its share in the vertex alpha, with the
	// road program the map's three-way blend tiles take (HeightMapRenderObjClass::renderExtraBlendTiles).
	Bool anyBlend = FALSE;
	for (size_t i = 0; i < visible.size() && !anyBlend; i++)
		anyBlend = m_skirtChunks[visible[i]].blendQuads > 0;
	if (anyBlend) {
		W3DShaderManager::ShaderTypes blendShader = W3DShaderManager::ST_ROAD_BASE;
		if (TheGlobalData->m_useLightMap && doCloud)
			blendShader = W3DShaderManager::ST_ROAD_BASE_NOISE12;
		else if (TheGlobalData->m_useLightMap)
			blendShader = W3DShaderManager::ST_ROAD_BASE_NOISE2;
		else if (doCloud)
			blendShader = W3DShaderManager::ST_ROAD_BASE_NOISE1;
		ShaderClass::Invalidate();
		ShaderClass layered = ShaderClass::_PresetOpaqueShader;
		layered.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
		if (modernFullMirror)
			layered.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		DX8Wrapper::Set_Shader(layered);
		DX8Wrapper::Set_Index_Buffer(m_skirtIndices, 0);
		W3DShaderManager::setTexture(0, texture);
		W3DShaderManager::setTexture(1, m_stageTwoTexture);
		W3DShaderManager::setTexture(2, m_stageThreeTexture);
		const Int blendPasses = W3DShaderManager::getShaderPasses(blendShader);
		for (Int pass = 0; pass < blendPasses; pass++) {
			W3DShaderManager::setShader(blendShader, pass);
			for (size_t i = 0; i < visible.size(); i++) {
				const SkirtChunk &chunk = m_skirtChunks[visible[i]];
				if (chunk.blendQuads == 0)
					continue;
				DX8Wrapper::Set_Vertex_Buffer(chunk.blendVertices);
				DX8Wrapper::Draw_Triangles(0, chunk.blendQuads*2, 0, chunk.blendQuads*4);
			}
		}
		if (blendPasses > 0)
			W3DShaderManager::resetShader(blendShader);
		DX8Wrapper::Set_Index_Buffer(m_skirtIndices, 0);
	}

	// the shroud texture's border texel, which its clamp carries out over all of it
	TextureClass *shroudTexture = m_shroud ? m_shroud->getShroudTexture() : NULL;
	m_skirtShrouded = shroudTexture && rinfo.Additional_Pass_Count();
	// Roads carried past the edge write no depth and lie on the skirt, so its shroud multiplies them
	// as the map's terrain pass does its own roads only when drawn after them (drawSkirtRoadShroud).
	// The mirror draws no roads.
	m_skirtShroudPending = m_skirtShrouded && !modernFullMirror && m_roadBuffer && !m_roadBuffer->m_edgeTrails.empty();
	if (m_skirtShrouded && !m_skirtShroudPending)
		drawSkirtShroudPass(modernFullMirror);

	DX8Wrapper::Set_Texture(0, NULL);
	DX8Wrapper::Set_Texture(1, NULL);
	m_stageTwoTexture->restore();
	ShaderClass::Invalidate();

	// The fade waits for the water, which draws a sea over the skirt (WaterRenderObjClass::addSkirtSeas)
	// and would stand bright to the rim over a fade laid under it.  The mirror has no water in it.
	if (modernFullMirror || TheWaterRenderObj == NULL)
		drawSkirtFade();
}

/** The skirt's chunks drawn by drawSkirt this frame once more, into the rim's colour by their vertex
alpha (TerrainSkirt::fade), over the ground and any sea on it, lifted clear of both (FADE_LIFT).  So the rim
meets the void past it, which takes the same colour below, and not a black one that read as a black sky over
it (drawSkirtBackdrop).  Once a drawSkirt; WaterRenderObjClass::Render calls it after the water.  Not
under the Atmosphere option, whose own fade closes on its haze colour by the rim
(DX11Post_Set_Atmosphere_Edge): a rim colour under the border's shroud beside it stood out as dark
slivers along the far crests. */
void BaseHeightMapRenderObjClass::drawSkirtFade(void)
{
	if (!m_skirtFadePending)
		return;
	m_skirtFadePending = FALSE;
	if (W3DShaderManager::isAtmosphereDrawn())
		return;
	const Vector3 rim = getSkirtRimColour();
	// The device's: the wrapper's record of this state can be its unknown marker, whose bits written back
	// left only alpha writing and the whole -d3d9 frame its clear colour.
	RenderUInt32 oldColourWrites = D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_ALPHA;
	DX8Wrapper::_Get_D3D_Device()->GetRenderState(D3DRS_COLORWRITEENABLE, &oldColourWrites);
	const unsigned oldTextureFactor = DX8Wrapper::Get_DX8_Render_State(D3DRS_TEXTUREFACTOR);
	if (!m_skirtChunks.empty() && m_skirtIndices != NULL && !m_skirtVisible.empty()) {
		ShaderClass fadeShader(ShaderClass::_PresetAlphaSolidShader);
		if (m_skirtFadeMirrored)
			fadeShader.Set_Cull_Mode(ShaderClass::CULL_MODE_DISABLE);
		Matrix3D lifted(Transform);
		lifted.Adjust_Z_Translation(TerrainSkirt::FADE_LIFT);
		DX8Wrapper::Set_Transform(D3DTS_WORLD, lifted);
		DX8Wrapper::Set_Material(m_vertexMaterialClass);
		DX8Wrapper::Set_Texture(0, NULL);
		DX8Wrapper::Set_Texture(1, NULL);
		DX8Wrapper::Set_Shader(fadeShader);
		DX8Wrapper::Apply_Render_State_Changes();
		DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_COLORARG2, D3DTA_TFACTOR);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, DX8Wrapper::Convert_Color(rim, 1.0f));
		if (DX8Wrapper::getBackBufferFormat() == WW3D_FORMAT_A8R8G8B8)
			DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_RED);
		DX8Wrapper::Set_Index_Buffer(m_skirtIndices, 0);
		for (size_t i = 0; i < m_skirtVisible.size(); i++) {
			const SkirtChunk &chunk = m_skirtChunks[m_skirtVisible[i]];
			DX8Wrapper::Set_Vertex_Buffer(chunk.vertices);
			DX8Wrapper::Draw_Triangles(0, chunk.quads*2, 0, chunk.quads*4);
		}
		DX8Wrapper::Set_Transform(D3DTS_WORLD, Transform);
		ShaderClass::Invalidate();
	}
	const unsigned UNKNOWN_STATE = 0x12345678;	// what Invalidate_Cached_Render_States leaves
	if (oldTextureFactor != UNKNOWN_STATE)
		DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, oldTextureFactor);
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, oldColourWrites);
}

/** The rim's colour over every pixel of the tactical view nothing drew (its depth still the clear's),
so the void past the rim is that colour and the frame's clear stays black for the load and score
screens and anything round the view.  RTS3DScene::Flush calls it once the opaque world is in and before
the sorted lists, so no translucent draw over the void (the water, a low sorted effect) is painted out.
Not in a mirror, and not under the Atmosphere option, whose sky fills the void. */
void BaseHeightMapRenderObjClass::drawSkirtBackdrop(void)
{
	if (!m_skirtBackdropPending)
		return;
	m_skirtBackdropPending = FALSE;
	if (W3DShaderManager::isAtmosphereDrawn() || TheTacticalView == NULL)
		return;
	RenderUInt32 oldColourWrites = D3DCOLORWRITEENABLE_RED|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_ALPHA;
	DX8Wrapper::_Get_D3D_Device()->GetRenderState(D3DRS_COLORWRITEENABLE, &oldColourWrites);	// as drawSkirtFade
	ShaderClass backdrop(ShaderClass::_PresetOpaqueSolidShader);
	backdrop.Set_Depth_Compare(ShaderClass::PASS_LEQUAL);
	backdrop.Set_Depth_Mask(ShaderClass::DEPTH_WRITE_DISABLE);
	DX8Wrapper::Set_Material(m_vertexMaterialClass);	// prelit: the quad's own colour
	DX8Wrapper::Set_Texture(0, NULL);
	DX8Wrapper::Set_Texture(1, NULL);
	DX8Wrapper::Set_Shader(backdrop);
	DX8Wrapper::Apply_Render_State_Changes();
	if (DX8Wrapper::getBackBufferFormat() == WW3D_FORMAT_A8R8G8B8)
		DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, D3DCOLORWRITEENABLE_BLUE|D3DCOLORWRITEENABLE_GREEN|D3DCOLORWRITEENABLE_RED);
	W3DShaderManager::drawViewport(DX8Wrapper::Convert_Color(getSkirtRimColour(), 1.0f), 1.0f);
	ShaderClass::Invalidate();
	DX8Wrapper::Set_DX8_Render_State(D3DRS_COLORWRITEENABLE, oldColourWrites);
}


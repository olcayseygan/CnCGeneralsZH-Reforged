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

// FILE: W3DTreeBuffer.cpp ////////////////////////////////////////////////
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
// File name: W3DTreeBuffer.cpp
//
// Created:   John Ahlquist, May 2001
//
// Desc:      Draw buffer to handle all the trees in a scene.
//
//-----------------------------------------------------------------------------

// ------------------------------------------------------------------------------------------------
/** Topple options */
// ------------------------------------------------------------------------------------------------
enum
{
	W3D_TOPPLE_OPTIONS_NONE			 = 0x00000000,
	W3D_TOPPLE_OPTIONS_NO_BOUNCE = 0x00000001,  ///< do not bounce when hit the ground
	W3D_TOPPLE_OPTIONS_NO_FX		 = 0x00000002	///< do not play any FX when hit the ground
};
//-----------------------------------------------------------------------------
//         Includes                                                      
//-----------------------------------------------------------------------------
#include "Platform/SunShadow.h"
#include "W3DDevice/GameClient/SunShadowCasterCull.h"
#include "W3DDevice/GameClient/W3DTreeBuffer.h"
#include "W3DDevice/GameClient/W3DGrassBuffer.h"
#include "W3DDevice/GameClient/FoliagePlacement.h"
#include "W3DDevice/GameClient/W3DWater.h"

#include <stdio.h>
#include <string.h>
#include <assetmgr.h>
#include <texture.h>
#include "Common/MapReaderWriterInfo.h"
#include "Common/TerrainTypes.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "Common/FileSystem.h" 
#include "Common/file.h"
#include "Common/JobSystem.h"
#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameLogic/ScriptEngine.h"
#include "GameClient/Snow.h"
#include "GameLogic/GameLogic.h"
#include "Lib/Clock.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameClient/ClientRandomValue.h"
#include "GameClient/GameClient.h"		// logic-frame gate for the sway phase
#include "GameClient/FXList.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/TreeGust.h"
#include "W3DDevice/GameClient/TerrainTex.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/Module/W3DTreeDraw.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShadow.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/W3DProjectedShadow.h"
#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/hlod.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/mesh.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/vertmaterial.h"
#include "d3dx9runtime.h"
#include "d3d8shadertranslate.h"
#include "Platform/RenderTypes.h"

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

// If TEST_AND_BLEND is defined, it will do an alpha test and blend.  Otherwise just alpha test. jba. [5/30/2003]
#define dontTEST_AND_BLEND 1

#define USE_STATIC 1

#define END_OF_PARTITION (-1)

#define DELETED_TREE_TYPE (-2)

/******************************************************************************
						W3DTreeTextureClass
******************************************************************************/
//-----------------------------------------------------------------------------
//         Public Functions                                                
//-----------------------------------------------------------------------------

//=============================================================================
// W3DTreeBuffer::W3DTreeTextureClass::W3DTreeTextureClass
//=============================================================================
/** Constructor. Calls parent constructor to create a 16 bit per pixel D3D 
texture of the desired height and mip level. */
//=============================================================================
W3DTreeBuffer::W3DTreeTextureClass::W3DTreeTextureClass(unsigned width, unsigned height) :
	TextureClass(width, height, 
		WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_ALL )
{
}

// Classify each mesh once while the CPU still has the top mip of the atlas.
// Tree instances reuse the mask on refills, including live option changes.
static void markLeafCards(TTreeType &tree, const D3DLOCKED_RECT &atlas, int width, int height)
{
	using namespace FoliagePlacement;
	tree.m_leafMask.clear();
	if (!tree.m_mesh || tree.m_tileWidth <= 0 || nameHas(tree.m_data->m_modelName.str(), "bush")) return;
	const int size = tree.m_tileWidth*TILE_PIXEL_EXTENT / (tree.m_halfTile ? 2 : 1);
	const int x = tree.m_textureOrigin.x, y = tree.m_textureOrigin.y + (tree.m_halfTile ? TILE_PIXEL_EXTENT/2 : 0);
	if (x < 0 || y < 0 || x+size > width || y+size > height) return;
	auto *model = tree.m_mesh->Peek_Model();
	const Vector3 *vertices = model->Get_Vertex_Array();
	const Vector2 *uv = model->Get_UV_Array_By_Index(0);
	const TriIndex *tris = model->Get_Polygon_Array();
	if (!vertices || !uv || !tris) return;
	tree.m_leafMask.resize(model->Get_Vertex_Count(),0);
	const auto corner = [&](unsigned i) -> Leaves::Corner {
		return {WWMath::Clamp(uv[i].U,0.f,1.f),WWMath::Clamp(uv[i].V,0.f,1.f),
			(vertices[i].Z-tree.m_minZ)*tree.m_invHeight};
	};
	const auto gap = [&](float u,float v) {
		if (!(u >= 0.f && u <= 1.f && v >= 0.f && v <= 1.f)) return false;
		const int px = x+(int)(.5f+u*(size-1)), py = y+(int)(.5f+v*(size-1));
		return ((const unsigned char*)atlas.pBits)[py*atlas.Pitch+px*4+3] < 112;
	};
	for (int i=0; i<model->Get_Polygon_Count(); ++i) {
		const unsigned a=tris[i].I, b=tris[i].J, c=tris[i].K;
		if (a>=tree.m_leafMask.size() || b>=tree.m_leafMask.size() || c>=tree.m_leafMask.size()) continue;
		if (Leaves::cutout(corner(a),corner(b),corner(c),gap))
			tree.m_leafMask[a]=tree.m_leafMask[b]=tree.m_leafMask[c]=1;
	}
}

//=============================================================================
// W3DTreeBuffer::W3DTreeTextureClass::update
//=============================================================================
/** Sets the tile bitmap data into the texture.  The tiles are placed with 4
	pixel borders around them, so that when the tiles are scaled and bilinearly
	interpolated, you don't get seams between the tiles.  */
//=============================================================================
int W3DTreeBuffer::W3DTreeTextureClass::update(W3DTreeBuffer *buffer)
{

	//Set to clamp.
	Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
	Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);

	IDirect3DSurface9 *surface_level;
	D3DSURFACE_DESC surface_desc;
	D3DLOCKED_RECT locked_rect;
	DX8_ErrorCode(Peek_D3D_Texture()->GetSurfaceLevel(0, &surface_level));
	DX8_ErrorCode(surface_level->GetDesc(&surface_desc));

	DX8_ErrorCode(surface_level->LockRect(&locked_rect, NULL, 0));

	Int tilePixelExtent = TILE_PIXEL_EXTENT;		 
//	Int numRows = surface_desc.Height/(tilePixelExtent+TILE_OFFSET);
#ifdef _DEBUG
	//DASSERT_MSG(tilesPerRow*numRows >= htMap->m_numBitmapTiles,Debug::Format ("Too many tiles.")); 
	//DEBUG_ASSERTCRASH((Int)surface_desc.Width >= tilePixelExtent*tilesPerRow, ("Bitmap too small."));
#endif
	if (surface_desc.Format == D3DFMT_A8R8G8B8) {
		Int tileNdx;
		Int pixelBytes = 4;
#if 0 // Fill unused texture for debug display.
		UnsignedInt cellX, cellY;
		for (cellX = 0; cellX < surface_desc.Width; cellX++) {
			for (cellY = 0; cellY < surface_desc.Height; cellY++) {
				UnsignedByte *pBGR = ((UnsignedByte *)locked_rect.pBits)+(cellY*surface_desc.Width+cellX)*pixelBytes;
				//*((Short*)pBGR) =  0x8000 + (((255-2*cellY)>>3)<<10) + ((4*cellX)>>4);
				*((Int*)pBGR) =  0xFF000000 | ( (((255-cellY))<<16) + ((cellX)) );
				
			}
		}
#endif
		for (tileNdx=0; tileNdx < buffer->getNumTiles(); tileNdx++) {
			TileData *pTile = buffer->getSourceTile(tileNdx);
			if (!pTile) continue;
			ICoord2D position = pTile->m_tileLocationInTexture;
			if (position.x<0) {
				continue;
			}
			Int i,j;
			for (j=0; j<tilePixelExtent; j++) {
				UnsignedByte *pBGR = pTile->getRGBDataForWidth(tilePixelExtent);
				pBGR += (tilePixelExtent-(1+j))*TILE_BYTES_PER_PIXEL*tilePixelExtent; // invert to match.
				Int row = position.y+j;
				UnsignedByte *pBGRA = ((UnsignedByte*)locked_rect.pBits) +
							row*locked_rect.Pitch;

				Int column = position.x;
				pBGRA += column*pixelBytes;
				for (i=0; i<tilePixelExtent; i++) {
					// 15 bit color *((Short*)pBGRA) = 0x8000 + ((pBGR[2]>>3)<<10) + ((pBGR[1]>>3)<<5) + (pBGR[0]>>3);
					*((Int *)pBGRA) = (pBGR[3]<<24) + (pBGR[2]<<16) + (pBGR[1]<<8) + (pBGR[0]); 
					pBGRA +=pixelBytes;
					pBGR +=TILE_BYTES_PER_PIXEL;
				}
			}
		}

		// The tile data goes away after upload. Inspect it once now so even a
		// mid-match toggle can reuse the mask without a GPU readback.
		for (int type=0; type<buffer->m_numTreeTypes; ++type)
			markLeafCards(buffer->m_treeTypes[type],locked_rect,surface_desc.Width,surface_desc.Height);
	}
	DX8_ErrorCode(surface_level->UnlockRect());
	surface_level->Release();
	DX8_ErrorCode(D3DXFilterTexture(Peek_D3D_Texture(), NULL, (UINT)0, D3DX_FILTER_BOX));	
	if (TheWritableGlobalData->m_textureReductionFactor) {
		DX8_ErrorCode(Peek_D3D_Texture()->SetLOD((UnsignedInt)TheWritableGlobalData->m_textureReductionFactor));
	}
	return(surface_desc.Height);
}


//=============================================================================
// W3DTreeBuffer::W3DTreeTextureClass::setLOD
//=============================================================================
/** Sets the lod of the texture to be loaded into the video card.  */
//=============================================================================
void W3DTreeBuffer::W3DTreeTextureClass::setLOD(Int LOD) const
{
	if (Peek_D3D_Texture()) {
		DX8_ErrorCode(Peek_D3D_Texture()->SetLOD((UnsignedInt)LOD));
	}
}
//=============================================================================
// W3DTreeBuffer::W3DTreeTextureClass::Apply
//=============================================================================
/** Sets the texture as the current D3D texture, and does some custom setup
(standard D3D setup, but beyond the scope of W3D).  */
//=============================================================================
void W3DTreeBuffer::W3DTreeTextureClass::Apply(unsigned int stage)
{
	// Do the base apply.
	TextureClass::Apply(stage);
}
//-----------------------------------------------------------------------------
//         Private Data                                                     
//-----------------------------------------------------------------------------

#ifdef TEST_AND_BLEND
// A W3D shader that does alpha, texturing, tests zbuffer, doesn't update zbuffer.
#define SC_ALPHA_DETAIL ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

#define SC_ALPHA_DETAIL_2X ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE2X, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

#else
#define SC_ALPHA_DETAIL ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
	ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

#define SC_ALPHA_DETAIL_2X ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
	ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE2X, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )
#endif
static ShaderClass detailAlphaShader(SC_ALPHA_DETAIL);
static ShaderClass detailAlphaShader2X(SC_ALPHA_DETAIL_2X);

// The shadow pass draws the same triangles flattened onto the ground, so it must not write z (the
// tree standing on the shadow is drawn right after it) and must not cull: flattening a leaf card
// reverses the winding of whichever half of the crown faces away from the sun, and culling would
// drop it.
#define SC_TREE_SHADOW ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass treeShadowShader(SC_TREE_SHADOW);

// The object trees' shadows carry their own colour on the vertex and their shape in the texture's
// alpha, so this one blends rather than tests: an alpha test would cut the soft edge of a frond off
// at whatever the reference happened to be.
#define SC_MODEL_SHADOW ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass modelShadowShader(SC_MODEL_SHADOW);

// How dark a leaf lands on the ground, 0-255. The blob decal uses 160 and that is far too heavy for
// a silhouette: the blob's alpha falls off towards its rim, a leaf's does not, and the crown's own
// cards overlap so the middle of a shadow is paid for twice. Tune here.
#define TREE_SHADOW_ALPHA 90

// Where the shadow's own alpha test cuts, 0-255. Anything above the gaps between the leaves.
#define TREE_SHADOW_ALPHAREF 12

// How far the shadow floats over the tree's own base height, in world units. Without it the two
// surfaces are coplanar at the trunk and fight for the depth buffer.
#define TREE_SHADOW_LIFT 1.0f

// A sun near the horizon projects a shadow hundreds of units long, over terrain the flat projection
// knows nothing about. Cap the stretch at this many tree heights.
#define TREE_SHADOW_MAX_STRETCH 3.0f

// The sun, as how far a tree's shadow reaches sideways for every unit of height.  Both kinds of
// tree shadow are the same shear about the ground, and this is the number it shears by.  FALSE
// with no sun high enough to cast one.
static Bool treeShadowStretch(Real &stretchX, Real &stretchY)
{
	stretchX = 0.0f;
	stretchY = 0.0f;
	if (TheW3DShadowManager == NULL) {
		return false;
	}
	Vector3 &sunPos = TheW3DShadowManager->getLightPosWorld(0);
	if (sunPos.Z <= 1.0f) {
		return false;
	}
	stretchX = -sunPos.X / sunPos.Z;
	stretchY = -sunPos.Y / sunPos.Z;
	Real stretchSq = stretchX*stretchX + stretchY*stretchY;
	if (stretchSq > TREE_SHADOW_MAX_STRETCH*TREE_SHADOW_MAX_STRETCH) {
		Real scale = TREE_SHADOW_MAX_STRETCH / WWMath::Sqrt(stretchSq);
		stretchX *= scale;
		stretchY *= scale;
	}
	return true;
}

// Shadows are wanted under either option.  The silhouette pass needs the vertex shader, since
// flattening the tree onto the ground is the shader's own sway arithmetic with different constants.
// Hardware without one keeps the blob, and so does classic graphics, because the blob is what every
// tree had in 2003.
static Bool treeSilhouetteShadows(IDirect3DVertexShader9 *treeVertexShader)
{
	return (TheGlobalData->m_useShadowDecals || TheGlobalData->m_useShadowVolumes) && treeVertexShader != 0
		&& TheW3DShadowManager != NULL && !TheGlobalData->m_classicGraphics;
}


/*
#define SC_ALPHA_DETAIL ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
	ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass detailAlphaShader(SC_ALPHA_DETAIL);
*/

/*
#define SC_ALPHA_DETAIL ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass detailAlphaShader(SC_ALPHA_DETAIL);
*/

/*
#define SC_ALPHA_MIRROR ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_SRC_ALPHA, \
	ShaderClass::DSTBLEND_ONE_MINUS_SRC_ALPHA, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass mirrorAlphaShader(SC_ALPHA_DETAIL);

// ShaderClass::PASS_ALWAYS, 

#define SC_ALPHA_2D ( SHADE_CNST(PASS_ALWAYS, DEPTH_WRITE_DISABLE, COLOR_WRITE_ENABLE, \
	SRCBLEND_SRC_ALPHA, DSTBLEND_ONE_MINUS_SRC_ALPHA, FOG_DISABLE, GRADIENT_DISABLE, \
	SECONDARY_GRADIENT_DISABLE, TEXTURING_ENABLE, DETAILCOLOR_DISABLE, DETAILALPHA_DISABLE, \
	ALPHATEST_DISABLE, CULL_MODE_ENABLE, DETAILCOLOR_DISABLE, DETAILALPHA_DISABLE) )
ShaderClass ShaderClass::_PresetAlpha2DShader(SC_ALPHA_2D);
*/
//-----------------------------------------------------------------------------
//         Private Functions                                               
//-----------------------------------------------------------------------------

//=============================================================================
// W3DTreeBuffer::cull
//=============================================================================
/** Culls the trees, marking the visible flag.  If a tree becomes visible, it sets
it's sortKey */
//=============================================================================
void W3DTreeBuffer::cull(const CameraClass * camera, const CameraClass *sunCamera)
{
	Int curTree;

	// Calulate the vector direction that the camera is looking at.
	Matrix3D camera_matrix = camera->Get_Transform();
	float zmod = -1;
	float x = zmod * camera_matrix[0][2] ;
	float y = zmod * camera_matrix[1][2] ;
	float z = zmod * camera_matrix[2][2] ;
	m_cameraLookAtVector.Set(x,y,z);

	/* Drawn whole (the skirt's scenery): every tree is in the buffers once, filled again only when a
		 tree comes or goes, and the device clips what the view leaves out.  Culled, the thousands past the
		 map's edge refilled the buffers on every frame the camera moved. */
	if (m_alwaysVisible) {
		if (m_alwaysVisibleTrees != m_numTrees) {
			m_alwaysVisibleTrees = m_numTrees;
			m_alwaysCasters = 0;
			for (curTree=0; curTree<m_numTrees; curTree++) {
				const Int type = m_trees[curTree].treeType;
				if (!m_trees[curTree].visible) {
					m_trees[curTree].visible = true;
					m_anythingChanged = true;
				}
				if (type >= 0 && m_treeTypes[type].m_doShadow)
					++m_alwaysCasters;
			}
		}
		if (sunCamera)
			m_sunCasterTrees = TheGlobalData->m_shadowsForProps ? m_numTrees : m_alwaysCasters;
		m_updateAllKeys = false;
		return;
	}

	/* A tree's silhouette shadow is drawn out of the same batch as the tree, so a tree culled by its
		 own outline took its shadow with it: the shadow of a tree just past the edge of the screen lay
		 on the ground in view and went out all at once.  Where that shadow is drawn, a tree whose
		 shadow can reach the view is in the batch too.  It lies flat at the tree's base. */
	Real stretchX, stretchY;
	const Bool castsSilhouette = treeSilhouetteShadows(m_dwTreeVertexShader) && treeShadowStretch(stretchX, stretchY);
	/* The sun pass culls every frame, and with the camera still the answer is the same flags, the same
		 keys and the same count as last time: every input is in the key, and every change to a tree's
		 bounds comes through m_anythingChanged or a new tree, which drop it.  A felled tree that has sunk
		 is taken out of the buffer on its own and stays counted until the next cull. */
	if (sunCamera) {
		static_assert(sizeof(PlaneClass) == 4*sizeof(Real), "the key copies the frustum planes as floats");
		Real key[SUN_CULL_KEY];
		memcpy(key, camera->Get_Frustum_Planes(), 6*sizeof(PlaneClass));
		memcpy(key+24, sunCamera->Get_Frustum_Planes(), 6*sizeof(PlaneClass));
		key[48] = castsSilhouette ? 1.0f : 0.0f;
		key[49] = castsSilhouette ? stretchX : 0.0f;
		key[50] = castsSilhouette ? stretchY : 0.0f;
		key[51] = TheGlobalData->m_shadowsForProps ? 1.0f : 0.0f;
		if (m_sunCullValid && m_sunCullTrees == m_numTrees && memcmp(key, m_sunCullKey, sizeof(key)) == 0) {
			m_updateAllKeys = false;
			return;
		}
		memcpy(m_sunCullKey, key, sizeof(key));
		m_sunCullTrees = m_numTrees;
		m_sunCullValid = TRUE;
	} else {
		m_sunCullValid = FALSE;
	}
	m_movedSinceCull = FALSE;
	/* Each tree is on the screen, in the sun's box alone (one shared buffer serves both views, and a tree
		 outside the screen can still cast onto it), near one of them, or neither.  The buffers hold the
		 near ones too, so a camera on the move refills them once every REFILL_MARGIN it travels: a fill
		 with every tree of a wooded map in it is a quarter of a million vertices, and it ran on every
		 frame the view moved.  Nothing is refilled while every tree the two views want is in already,
		 unless the buffers hold far more than they do (the camera has come back down). */
	const Real REFILL_MARGIN = 150.0f;
	const Int MOST_SPARE_TREES = 500;
	enum TreeNeed { NEED_NONE, NEED_NEAR, NEED_SUN, NEED_SCREEN };
	UnsignedByte need[MAX_TREES];
	/* In dense woods the sun's box wants more trees than the buffers hold.  A tree that comes into the box
		 then only takes the room of another, so it waits until the camera has gone somewhere: one shaken by
		 explosions swung the box to and fro, and a battle filled the buffers again on every other picture.
		 A tree on the screen that found no room waits the same way. */
	const Real CAMERA_HAS_MOVED = 50.0f;
	const Real COS_CAMERA_HAS_TURNED = 0.98f;	// 11 degrees, which swings the view as far at 250 units
	const Bool cameraWentSomewhere =
		(camera_matrix.Get_Translation() - m_lastFillCamera.Get_Translation()).Length2() > sqr(CAMERA_HAS_MOVED)
		|| Vector3::Dot_Product(camera_matrix.Get_Z_Vector(), m_lastFillCamera.Get_Z_Vector()) < COS_CAMERA_HAS_TURNED;
	const Bool sunMayAsk = !m_lastFillLeftSomeOut || cameraWentSomewhere;
	Int wanted = 0;
	Int inBuffers = 0;
	Bool refill = m_anythingChanged;
	for (curTree=0; curTree<m_numTrees; curTree++) {
		const TTree &tree = m_trees[curTree];
		need[curTree] = NEED_NONE;
		if (tree.treeType < 0 || m_treeTypes[tree.treeType].m_mesh == 0)
			continue;
		SphereClass bounds = cullBounds(tree);
		if (!camera->Cull_Sphere(bounds) || (castsSilhouette && shadowCanReachView(camera->Get_Frustum(),
				bounds, tree.location.Z, stretchX, stretchY)))
			need[curTree] = NEED_SCREEN;
		else if (sunCamera && !sunCamera->Cull_Sphere(bounds))
			need[curTree] = NEED_SUN;
		else {
			bounds.Radius += REFILL_MARGIN;
			if (!camera->Cull_Sphere(bounds) || (sunCamera && !sunCamera->Cull_Sphere(bounds)))
				need[curTree] = NEED_NEAR;
		}
		wanted += need[curTree] != NEED_NONE;
		inBuffers += tree.visible;
		if (need[curTree] == NEED_SCREEN)
			refill = refill || !tree.visible || (tree.bufferNdx < 0 && cameraWentSomewhere);
		else if (need[curTree] == NEED_SUN)
			refill = refill || (!tree.visible && sunMayAsk);
	}
	refill = refill || inBuffers > 2 * wanted + MOST_SPARE_TREES;

	/* The fill takes trees in index order and stops at usableBuffers, so a box over dense woodland (the
		 freecam's is the whole map) would push trees in plain view out.  The screen's own trees go in
		 first, then the box's, then the near ones, each while the room left over holds them.
		 ponytail: one whole buffer is kept spare for what each buffer's last break wastes; an exact
		 packing would have to fill the screen's trees first, which the fill loop does not do. */
	if (refill) {
		Int roomVertices = (usableBuffers() - 1) * MAX_TREE_VERTEX;
		Int roomIndices = (usableBuffers() - 1) * MAX_TREE_INDEX;
		m_lastFillLeftSomeOut = FALSE;
		m_lastFillCamera = camera_matrix;
		for (Int round=NEED_SCREEN; round>NEED_NONE; round--) {
			for (curTree=0; curTree<m_numTrees; curTree++) {
				if (need[curTree] != round)
					continue;
				MeshModelClass *model = m_treeTypes[m_trees[curTree].treeType].m_mesh->Peek_Model();
				const Int vertices = model->Get_Vertex_Count();
				const Int indices = 3 * model->Get_Polygon_Count();
				if (round != NEED_SCREEN && (vertices > roomVertices || indices > roomIndices)) {
					need[curTree] = NEED_NONE;
					m_lastFillLeftSomeOut = TRUE;
					continue;
				}
				roomVertices -= vertices;
				roomIndices -= indices;
			}
		}
	}

	if (sunCamera)
		m_sunCasterTrees = 0;
	for (curTree=0; curTree<m_numTrees; curTree++) {
		Bool doKey = false;	// We calculate the key when a tree becomes visible.
		const Int type = m_trees[curTree].treeType;
		const Bool visible = refill ? need[curTree] != NEED_NONE : m_trees[curTree].visible;
		if (sunCamera && visible && type >= 0 && (m_treeTypes[type].m_doShadow || TheGlobalData->m_shadowsForProps))
			++m_sunCasterTrees;	// what loadTreesInVertexAndIndexBuffers gives a shadow range
		if (visible != m_trees[curTree].visible) {
			m_trees[curTree].visible=visible;
			m_anythingChanged = true;
			if (visible) {
				doKey = true;
			}
		}
		// Also calculate sort key if a tree is visible, and the view changed setting m_updateAllKeys to true.
		if (doKey || (visible&&m_updateAllKeys)) {
			// The sort key is essentially the distance of location in the direction of the 
			// camera look at.
			m_trees[curTree].sortKey = Vector3::Dot_Product(m_trees[curTree].location, m_cameraLookAtVector); 
		}
	}
	m_updateAllKeys = false;
}
//=============================================================================
// W3DTreeBuffer::getPartitionBucket
//=============================================================================
/** Returns the bucket index into m_areaPartition for a given location. */
//=============================================================================
Int W3DTreeBuffer::getPartitionBucket(const Coord3D &pos) const
{
	Real x = pos.x;
	Real y = pos.y;
	if (x<m_bounds.lo.x) x = m_bounds.lo.x;
	if (y<m_bounds.lo.y) y = m_bounds.lo.y;
	if (x>m_bounds.hi.x) x = m_bounds.hi.x;
	if (y>m_bounds.hi.y) y = m_bounds.hi.y;
	Int xIndex = REAL_TO_INT_FLOOR ( (x/(m_bounds.hi.x-m_bounds.lo.x)) * (PARTITION_WIDTH_HEIGHT-0.1f) );
	Int yIndex = REAL_TO_INT_FLOOR ( (y/(m_bounds.hi.y-m_bounds.lo.y)) * (PARTITION_WIDTH_HEIGHT-0.1f) );
	DEBUG_ASSERTCRASH(xIndex>=0 && yIndex>=0 && xIndex<PARTITION_WIDTH_HEIGHT && yIndex<PARTITION_WIDTH_HEIGHT, ("Invalid range."));
	return yIndex*PARTITION_WIDTH_HEIGHT + xIndex;
}

//=============================================================================
// W3DTreeBuffer::cull
//=============================================================================
/** Culls the trees, marking the visible flag.  If a tree becomes visible, it sets
it's sortKey */
//=============================================================================
void W3DTreeBuffer::updateSway(const BreezeInfo& info)
{
	Int i;
	for	(i=0; i<NUM_SWAY_ENTRIES; i++) {
		Real factor = Cos(i*2.0f*PI/(NUM_SWAY_ENTRIES+1.0f));
		Real angle = info.m_lean + (info.m_intensity  * factor);
		Real S = Sin(angle);
		Real C = Cos(angle);
		m_swayOffsets[i].X = info.m_directionVec.x * S;
		m_swayOffsets[i].Y = info.m_directionVec.y * S;
		m_swayOffsets[i].Z = C - 1.0f;
	}
	
	Real delta				= info.m_randomness * 0.5f;
	for	(i=0; i<m_numTrees; i++) {
		m_trees[i].swayType = 1+GameClientRandomValue(0, MAX_SWAY_TYPES-1);
	}
	for (i=0; i<MAX_SWAY_TYPES; i++) {
		m_curSwayStep[i] = NUM_SWAY_ENTRIES / (Real)info.m_breezePeriod;
		m_curSwayStep[i]	*= GameClientRandomValueReal(1.0f-delta, 1.0f+delta);
		if (m_curSwayStep[i]<0.0f) {
			m_curSwayStep[i] = 0.0f;
		}
		m_curSwayOffset[i] = 0;
		m_curSwayFactor[i] = GameClientRandomValueReal(1.0f-delta, 1.0f+delta);
	}	
	m_curSwayVersion = info.m_breezeVersion;
}

#if 0 // sort is not used, and messes up the order jba. [6/6/2003]
//=============================================================================
// W3DTreeBuffer::sort
//=============================================================================
/** Sorts the trees.  Does num_iterations of a bubble sort.  This is good because
it ends immediately if the trees are already sorted (which is most of the time)
and will perform a fixed amount of work each frame until it becomes sorted. */
//=============================================================================
void W3DTreeBuffer::sort(Int numIterations)
{
	// sort in descending order.
	Int iter;
	Bool swap = false;
	for (iter = 0; iter<numIterations; iter++) {
		Int cur = 0;
		// Note - only sorts the visible trees.
		while (cur<m_numTrees-iter && !m_trees[cur].visible) {
			cur++;
		}
		Int i;
		for (i=cur+1; i<m_numTrees-iter; i++) {
			if (m_trees[i].visible) {
				if (m_trees[cur].sortKey > m_trees[i].sortKey) {
					TTree tmp = m_trees[cur];
					m_trees[cur] = m_trees[i];
					m_trees[i] = tmp;
					swap = true;
				}
				cur = i;
			}
		}
		if (!swap) {
			return;
		}
		m_anythingChanged = true;
	}
}
#endif 

/********** GDIFileStream2 class ****************************/
class GDIFileStream2 : public InputStream
{
protected:
	File* m_file;
public:
	GDIFileStream2():m_file(NULL) {};
	GDIFileStream2(File* pFile):m_file(pFile) {};
	virtual Int read(void *pData, Int numBytes) {
		return(m_file?m_file->read(pData, numBytes):0);
	};
};

//=============================================================================
// W3DTreeBuffer::updateTexture
//=============================================================================
/** Creates a new texture. */
//=============================================================================
void W3DTreeBuffer::updateTexture(void)
{
	
	// Thirty-two tiles across, the way the terrain atlas is, so the bigger tiles fit the
	// same number of trees.
	const Int MAX_TEX_WIDTH = 32*TILE_PIXEL_EXTENT;

	Int i, j;
	Int maxHeight = 0;
	const Int maxTilesPerRow = 32;

	REF_PTR_RELEASE(m_treeTexture);

	Bool availableGrid[maxTilesPerRow][maxTilesPerRow];
	Int row, column;
	for (row=0; row<maxTilesPerRow; row++) {
		for (column=0; column<maxTilesPerRow; column++) {
			availableGrid[row][column] = true;
		}
	}

	for (i=0; i<m_numTiles; i++) {
		REF_PTR_RELEASE (m_sourceTiles[i]);
	}
	m_numTiles = 0;
	File *theFile = NULL;
	for (i=0; i<m_numTreeTypes; i++) {
		char texturePath[ _MAX_PATH ];
		m_treeTypes[i].m_numTiles = 0;
		snprintf( texturePath, ARRAY_SIZE(texturePath), "%s%s",TERRAIN_TGA_DIR_PATH, m_treeTypes[i].m_textureName.str() );
		theFile = TheFileSystem->openFile( texturePath, File::READ|File::BINARY);
		if (theFile==NULL) {
			snprintf( texturePath, ARRAY_SIZE(texturePath), "%s%s",TGA_DIR_PATH, m_treeTypes[i].m_textureName.str() );
			theFile = TheFileSystem->openFile( texturePath, File::READ|File::BINARY);
		}
		if (theFile != NULL) {
			GDIFileStream2 theStream(theFile);
			InputStream *pStr = &theStream;
			Bool halfTile;
			Int numTiles = WorldHeightMap::countTiles(pStr, &halfTile);
			Int width;
			for (width = 10; width >= 1; width--) {
				if (numTiles >= width*width) {
					numTiles = width*width;
					break;
				}
			}
			Bool texFound = false;
			for	(j=0; j<i; j++) {
				if (m_treeTypes[j].m_textureName.compareNoCase(m_treeTypes[i].m_textureName)==0) {
					m_treeTypes[i].m_firstTile = 0;
					m_treeTypes[i].m_tileWidth = width;
					m_treeTypes[i].m_halfTile = halfTile;
					m_treeTypes[i].m_numTiles = 0;
					texFound = true;
					break;
				}
			}
			if (texFound) {
				theFile->close();
				continue;
			}
			if (m_numTiles+numTiles<=MAX_TILES) {
				theFile->seek(0, File::START);
				m_treeTypes[i].m_firstTile = m_numTiles;
				m_treeTypes[i].m_tileWidth = width;
				m_treeTypes[i].m_numTiles = numTiles;
				m_treeTypes[i].m_halfTile = halfTile;
				WorldHeightMap::readTiles(pStr, m_sourceTiles+m_treeTypes[i].m_firstTile, width);	
				m_numTiles += numTiles;
			} else {
				m_treeTypes[i].m_firstTile = 0;
				m_treeTypes[i].m_tileWidth = 0;
				m_treeTypes[i].m_numTiles = 0;
			}
			theFile->close();
		} else {
			DEBUG_CRASH(("Could not find texture %s\n", m_treeTypes[i].m_textureName.str()));
			m_treeTypes[i].m_firstTile = 0;
			m_treeTypes[i].m_tileWidth = 0;
			m_treeTypes[i].m_numTiles = 0;
		}
	}

	Int tmpWidth = 8;
	while (tmpWidth*tmpWidth<m_numTiles) {
		tmpWidth*=2;
	}
	Int tilesPerRow = tmpWidth;
	m_textureWidth = tmpWidth*TILE_PIXEL_EXTENT;
	
	if (m_textureWidth>MAX_TEX_WIDTH) {
		m_textureWidth = 64;
		m_textureHeight = 64;
		if (m_treeTexture==NULL) {
			m_treeTexture = new TextureClass("missing.tga");
		}
		DEBUG_CRASH(("Too many trees in a scene."));
		return;
	}

	for (i=0; i<m_numTiles; i++) {
		if (m_sourceTiles[i]) {
			m_sourceTiles[i]->m_tileLocationInTexture.x = -1;
			m_sourceTiles[i]->m_tileLocationInTexture.y = -1;
		}
	}	 

	/* put the tree tiles into the texture */
	Int texClass;
	Int tileWidth;
	for (tileWidth = tilesPerRow; tileWidth>0; tileWidth--) {
		for (texClass=0; texClass<m_numTreeTypes; texClass++) {
			Int width = m_treeTypes[texClass].m_tileWidth;
			if (width != tileWidth) continue;
			Bool texFound = false;
			for	(i=0; i<texClass; i++) {
				if (m_treeTypes[i].m_textureName.compareNoCase(m_treeTypes[texClass].m_textureName)==0) {
					m_treeTypes[texClass].m_textureOrigin.x = m_treeTypes[i].m_textureOrigin.x;
					m_treeTypes[texClass].m_textureOrigin.y = m_treeTypes[i].m_textureOrigin.y;
					texFound = true;
					break;
				}
			}
			if (texFound) {
				continue;
			}

			// Find an available block of space.
			Bool found = false;
			for (row=0; row<(tilesPerRow-width)+1 && !found; row++) {
				for (column=0; column<(tilesPerRow-width)+1 && !found; column++) {
					if (availableGrid[row][column]) {
						Bool open = true;
						for (i=0; i<width && open; i++) {
							for (j=0; j<width&&open; j++) {
								if (!availableGrid[row+j][column+i]) {
									open = false;
								}
							}
						}
						if (open) found = true;
						break;
					}
				}
				if (found) break;
			}
			if (!found) {
				m_treeTypes[texClass].m_textureOrigin.x = 0;
				m_treeTypes[texClass].m_textureOrigin.y = 0;
				continue;
			}

			Int xOrigin = column*(TILE_PIXEL_EXTENT);
			Int yOrigin = row*(TILE_PIXEL_EXTENT);
			m_treeTypes[texClass].m_textureOrigin.x = xOrigin;
			m_treeTypes[texClass].m_textureOrigin.y = yOrigin;
			Int classHeight = yOrigin + width*TILE_PIXEL_EXTENT;
			if (maxHeight < classHeight) maxHeight = classHeight;

			for (i=0; i<width; i++) {
				for (j=0; j<width; j++) {
					availableGrid[row+j][column+i] = false;
					Int baseNdx = m_treeTypes[texClass].m_firstTile + i + j*width;
					Int x = xOrigin + i*TILE_PIXEL_EXTENT;
					Int y = yOrigin + ((width-j)-1)*TILE_PIXEL_EXTENT;
					m_sourceTiles[baseNdx]->m_tileLocationInTexture.x = x;
					m_sourceTiles[baseNdx]->m_tileLocationInTexture.y = y;
				}
			}
		}
	}
	DEBUG_ASSERTCRASH(maxHeight<=m_textureWidth, ("Bad max height."));
	W3DTreeTextureClass *tex = new W3DTreeTextureClass((UnsignedInt)m_textureWidth, (UnsignedInt)m_textureWidth);
	m_textureHeight = tex->update(this);

	m_treeTexture = tex;
	
	for (i=0; i<m_numTiles; i++) {
		REF_PTR_RELEASE (m_sourceTiles[i]);
	}
	//	m_treeTexture = NEW_REF (TextureClass, (m_treeTypes[0].m_textureName.str()));

}

/**Adjust the resolution of tree texture uploaded to the video card.  The system memory
version always remains at full resolution.  Someone should probably optimize this at
some point since it wastes a lot of system memory on low-end systems. -MW
*/
void W3DTreeBuffer::setTextureLOD(Int lod)
{
	if (m_treeTexture)
		((W3DTreeTextureClass*)m_treeTexture)->setLOD(lod);
}

//=============================================================================
// W3DTreeBuffer::doLighting
//=============================================================================
/** Calculates the diffuse lighting as affected by dynamic lighting. */
//=============================================================================
UnsignedInt W3DTreeBuffer::doLighting(const Vector3 *normal,  
															const GlobalData::TerrainLighting	*objectLighting, const Vector3 *lightRays,
															const Vector3 *emissive, UnsignedInt vertDiffuse, Real &sunExposure) const
{

	Real shadeR, shadeG, shadeB;
	Real shade;
	shadeR = objectLighting[0].ambient.red+emissive->X;	//only the first light contributes to ambient
	shadeG = objectLighting[0].ambient.green+emissive->Y;
	shadeB = objectLighting[0].ambient.blue+emissive->Z;

	Int i;
	for	(i=0; i<MAX_GLOBAL_LIGHTS; i++) {
		shade = Vector3::Dot_Product(lightRays[i], *normal);

		if (shade > 1.0) shade = 1.0;
		if(shade < 0.0f) shade = 0.0f;
		if (i == 0) sunExposure = shade;
		shadeR += shade*objectLighting[i].diffuse.red;
		shadeG += shade*objectLighting[i].diffuse.green;
		shadeB += shade*objectLighting[i].diffuse.blue;	
	}

	if (shadeR > 1.0) shadeR = 1.0;
	if(shadeR < 0.0f) shadeR = 0.0f;
	if (shadeG > 1.0) shadeG = 1.0;
	if(shadeG < 0.0f) shadeG = 0.0f;
	if (shadeB > 1.0) shadeB = 1.0;
	if(shadeB < 0.0f) shadeB = 0.0f;
	
	if (vertDiffuse!=0xFFFFFFFF) {
		shade = vertDiffuse&0xff; //blue;
		shadeB *= shade/255.0f;
		shade = (vertDiffuse>>8)&0xFF; // green;
		shadeG *= shade/255.0f;
		shade = (vertDiffuse>>16)&0xFF; // red;
		shadeR *= shade/255.0f;
	}

	shadeR*=255.0f;
	shadeG*=255.0f;
	shadeB*=255.0f;
	const Real alpha = 255.0;
	return REAL_TO_UNSIGNEDINT(shadeB) | (REAL_TO_INT(shadeG) << 8) | (REAL_TO_INT(shadeR) << 16) | ((Int)alpha << 24);
	
}

//=============================================================================
// W3DTreeBuffer::varietyScale, varietyHeight
//=============================================================================
/** With GroundFoliage on, no two trees of a kind are the same: a size within 20% either way, up to
12% brighter or darker and 10% warmer or cooler, hashed from where the tree stands.  Drawn only: the
tree's own scale, which a save keeps and the bounds and the toppling read, is left alone, and the
sun's map draws from the same buffers, so its shadow is the size it is drawn.  Off, both are one
and the picture is EA's.  A FractalTrees model's own scale is in here too, drawn only like the rest. */
//=============================================================================
Real W3DTreeBuffer::varietyScale(const TTree &tree) const
{
	const Real modelScale = m_treeTypes[tree.treeType].m_modelScale;
	if (!m_varietyBaked) {
		return modelScale;
	}
	const UnsignedInt h = FoliagePlacement::hash((Int)floorf(tree.location.X), (Int)floorf(tree.location.Y), 0x2001);
	return modelScale * (0.8f + 0.4f * FoliagePlacement::unit(h));
}

/** And on top of that a height of its own, 0.8 to 1.35 of what its size gives: a stand of one kind
reads as different trees by its outline, which an even size change alone barely showed. */
Real W3DTreeBuffer::varietyHeight(const TTree &tree) const
{
	if (!m_varietyBaked) {
		return 1.0f;
	}
	const UnsignedInt h = FoliagePlacement::hash((Int)floorf(tree.location.X), (Int)floorf(tree.location.Y), 0x2004);
	return 0.8f + 0.55f * FoliagePlacement::unit(h);
}

/** The jitter scales a tree about where it stands, so its sphere's middle moves with it: the sphere
round every drawn size grows by the jitter's share of the radius and of the middle's distance from
the foot.  Off, the bounds as they always were. */
SphereClass W3DTreeBuffer::cullBounds(const TTree &tree) const
{
	if (!m_varietyBaked) {
		return tree.bounds;
	}
	// Across, the size alone: 0.8 to 1.2 about the foot.  Up, the size and the height together: 0.64
	// to 1.62 about the foot, so the middle goes up to 1.13 of its height over the foot.  Round that
	// middle every drawn point lies within the radius times the largest stretch (1.62, up) plus how
	// far the stretches can move the sphere's own middle: 0.2 of its offset across, 0.49 of it up.
	const Vector3 offset = tree.bounds.Center - tree.location;
	SphereClass grown = tree.bounds;
	grown.Center.Z = tree.location.Z + offset.Z * 1.13f;
	grown.Radius = tree.bounds.Radius * 1.62f
		+ sqrtf(0.04f * (offset.X * offset.X + offset.Y * offset.Y) + 0.2401f * offset.Z * offset.Z);
	return grown;
}

/** A tree on snow ground: the Terrain.ini class of the tile under it is one of the snow ones, or its
name says snow.  Asked once a tree, the first fill with the option on. */
Bool W3DTreeBuffer::standsOnSnow(TTree &tree) const
{
	if (tree.snowState < 0) {
		tree.snowState = 0;
		WorldHeightMap *map = TheTerrainRenderObject ? TheTerrainRenderObject->getMap() : NULL;
		if (map) {
			const AsciiString name = map->getTerrainNameAt(tree.location.X, tree.location.Y);
			TerrainType *terrain = TheTerrainTypes ? TheTerrainTypes->findTerrain(name) : NULL;
			const TerrainClass terrainClass = terrain ? terrain->getClass() : TERRAIN_NONE;
			const Bool snow = terrainClass == TERRAIN_SNOW_1 || terrainClass == TERRAIN_SNOW_2 || terrainClass == TERRAIN_SNOW_3
				|| terrainClass == TERRAIN_RUGGED_SNOW || terrainClass == TERRAIN_FLAT_SNOW
				|| FoliagePlacement::nameHas(name.str(), "snow");
			tree.snowState = snow ? 1 : 0;
		}
	}
	return tree.snowState == 1;
}

UnsignedInt W3DTreeBuffer::snowColour(Bool snowy, UnsignedInt colour, Real height) const
{
	if (!snowy) {
		return colour;
	}
	// the crown's tips most, the trunk's foot not at all
	const Real h = WWMath::Clamp(height, 0.0f, 1.0f);
	const Real white = 0.6f * h * sqrtf(h);
	const Real r = ((colour >> 16) & 0xFF) + (235.0f - ((colour >> 16) & 0xFF)) * white;
	const Real g = ((colour >> 8) & 0xFF) + (240.0f - ((colour >> 8) & 0xFF)) * white;
	const Real b = (colour & 0xFF) + (250.0f - (colour & 0xFF)) * white;
	return (colour & 0xFF000000u) | (REAL_TO_UNSIGNEDINT(r) << 16) | (REAL_TO_UNSIGNEDINT(g) << 8) | REAL_TO_UNSIGNEDINT(b);
}

//=============================================================================
// W3DTreeBuffer::getTreeForFoliage
//=============================================================================
Bool W3DTreeBuffer::getTreeForFoliage(Int i, Vector3 *location, Bool *conifer) const
{
	if (i < 0 || i >= m_numTrees || m_trees[i].treeType < 0 || m_trees[i].m_toppleState != TOPPLE_UPRIGHT) {
		return FALSE;
	}
	const W3DTreeDrawModuleData *data = m_treeTypes[m_trees[i].treeType].m_data;
	*location = m_trees[i].location;
	*conifer = data != NULL && FoliagePlacement::coniferName(data->m_modelName.str());
	return TRUE;
}

//=============================================================================
// W3DTreeBuffer::loadTreesInVertexAndIndexBuffers
//=============================================================================
/** Loads the trees into the vertex buffer for drawing. */
//=============================================================================
void W3DTreeBuffer::loadTreesInVertexAndIndexBuffers(RefRenderObjListIterator *pDynamicLightsIterator)
{
	if (!m_indexTree[0] || !m_vertexTree[0] || !m_initialized) {
		return;
	}
	if (!m_anythingChanged) {
		return;
	}

	if (m_shadow == NULL && TheW3DProjectedShadowManager) {
		Shadow::ShadowTypeInfo shadowInfo;
		shadowInfo.m_ShadowName[0] = 0;
		shadowInfo.allowUpdates=FALSE;	//shadow image will never update
		shadowInfo.allowWorldAlign=TRUE;	//shadow image will wrap around world objects
		shadowInfo.m_type = (ShadowType)SHADOW_DECAL;
		shadowInfo.m_sizeX=20;
		shadowInfo.m_sizeY=20;
		shadowInfo.m_offsetX=0;
		shadowInfo.m_offsetY=0;
		m_shadow = TheW3DProjectedShadowManager->createDecalShadow(&shadowInfo);
	}
	
	m_anythingChanged = false;
	m_varietyBaked = W3DGrassBuffer::wanted();
	// the device that reads the baked bytes back, never Direct3D 9's retail Trees.vso: it keeps the
	// leaves' packed alpha and would cut the crowns away
	m_enhancedTreesBaked = TheGlobalData->m_enhancedTrees && W3DGrassBuffer::available();
	m_leavesBaked = TheGlobalData->m_leafLightingMotion && W3DGrassBuffer::available();
	Int curTree=0;
	Int bNdx;
	for (bNdx=0; bNdx<MAX_BUFFERS; ++bNdx) m_shadowRanges[bNdx].clear();
	// A slot is only a tree's while this fill gives it one: updateVertexBuffer writes a moved tree
	// into its slot alone, and a slot left over from an older fill now holds some other tree.
	// The fill writes every tree it takes in as it stands, so nothing moved is left to write.
	for (curTree=0; curTree<m_numTrees; curTree++) {
		m_trees[curTree].bufferNdx = -1;
		m_trees[curTree].moved = false;
	}
	m_movedTrees.clear();
	curTree = 0;
	for (bNdx=0; bNdx<MAX_BUFFERS; bNdx++) {
		m_curNumTreeVertices[bNdx] = 0;
		m_curNumTreeIndices[bNdx] = 0;
		if (curTree >= m_numTrees || bNdx >= usableBuffers()) {
			break;
		}
		if (m_vertexTree[bNdx] == NULL) {
			allocateTreeBuffer(bNdx);
		}
		VertexFormatXYZNDUV1 *vb;
		UnsignedShort *ib;
		// Lock the buffers.
	#ifdef USE_STATIC
		DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_indexTree[bNdx], 0);
		DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexTree[bNdx], 0);
	#else 
		DX8IndexBufferClass::WriteLockClass lockIdxBuffer(m_indexTree[bNdx], D3DLOCK_DISCARD);
		DX8VertexBufferClass::WriteLockClass lockVtxBuffer(m_vertexTree[bNdx], D3DLOCK_DISCARD);
	#endif
		vb=(VertexFormatXYZNDUV1*)lockVtxBuffer.Get_Vertex_Array();
		ib = lockIdxBuffer.Get_Index_Array();
		// a failed lock - a device that has gone away - hands back nothing to write into
		if (vb == NULL || ib == NULL) {
			DEBUG_LOG(("TREEBUFFER lock failed on buffer %d (vb %d ib %d), %d trees not drawn\n",
				bNdx, vb!=NULL, ib!=NULL, m_numTrees-curTree));
			continue;
		}
		// Give each tree its place in the buffers here, in index order; the job pool writes them after.
		m_fills.clear();
		for ( ;curTree<m_numTrees;curTree++) {
			Int type = m_trees[curTree].treeType;
			if (type<0) {
				continue; // Deleted tree. [6/9/2003]
			}
			if (!m_trees[curTree].visible) continue;
			if (m_treeTypes[type].m_mesh == 0) {
				continue;
			}

			Int startVertex = m_curNumTreeVertices[bNdx];
			Int numVertex = m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Count();
			// If we happen to have too many trees, stop.
			if (m_curNumTreeVertices[bNdx]+numVertex+2>= MAX_TREE_VERTEX) {
				DEBUG_LOG(("TREEBUDGET buffer %d full at %d vertices, tree %d of %d\n",
					bNdx, m_curNumTreeVertices[bNdx], curTree, m_numTrees));
				break;
			}
			Int numIndex = m_treeTypes[type].m_mesh->Peek_Model()->Get_Polygon_Count();
			if (m_curNumTreeIndices[bNdx]+3*numIndex+6 >= MAX_TREE_INDEX) {
				DEBUG_LOG(("TREEBUDGET buffer %d full at %d indices, tree %d of %d\n",
					bNdx, m_curNumTreeIndices[bNdx], curTree, m_numTrees));
				break;
			}
			m_trees[curTree].firstIndex = startVertex;
			m_trees[curTree].bufferNdx = bNdx;
			m_trees[curTree].vertexCount = numVertex;

			const Int firstShadowIndex = m_curNumTreeIndices[bNdx];
			TreeFill fill;
			fill.tree = curTree;
			fill.firstIndex = firstShadowIndex;
			fill.snowy = m_varietyBaked && standsOnSnow(m_trees[curTree]);
			fill.emissive.Set(0.0f,0.0f,0.0f);
			fill.normals = m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Normal_Array();
			MaterialInfoClass * matInfo = m_treeTypes[type].m_mesh->Get_Material_Info();
			if (matInfo) {
				VertexMaterialClass *vertMat = matInfo->Peek_Vertex_Material(0);
				if (vertMat) {
					vertMat->Get_Emissive(&fill.emissive);
				}
			}
			REF_PTR_RELEASE(matInfo);
			m_fills.push_back(fill);

			m_curNumTreeVertices[bNdx] += numVertex;
			const Int shadowCount = 3*numIndex;
			m_curNumTreeIndices[bNdx] += shadowCount;
			if (shadowCount && (m_treeTypes[type].m_doShadow || TheGlobalData->m_shadowsForProps)) {
				std::vector<ShadowRange> &ranges = m_shadowRanges[bNdx];
				if (!ranges.empty() && ranges.back().first + ranges.back().count == firstShadowIndex)
					ranges.back().count += shadowCount;
				else ranges.push_back({firstShadowIndex, shadowCount});
			}
		}
		const Int TREES_PER_CLAIM = 8;
		TreeFillJob job = { this, vb, ib };
		JobSystem::parallel_for((Int)m_fills.size(), TREES_PER_CLAIM, fillTreeJob, &job);
	}
}

void W3DTreeBuffer::fillTreeJob(Int index, void *context)
{
	const TreeFillJob &job = *(const TreeFillJob *)context;
	job.buffer->fillTree(job.buffer->m_fills[index], job.vertices, job.indices);
}

//=============================================================================
// W3DTreeBuffer::fillTree
//=============================================================================
/** Writes one tree's vertices and indices into the place the fill gave it.  Runs on the job pool, so
it writes nothing but that place: what takes a reference count or a string came with the fill. */
//=============================================================================
void W3DTreeBuffer::fillTree(const TreeFill &fill, VertexFormatXYZNDUV1 *vertices, UnsignedShort *indices) const
{
	const TTree &tree = m_trees[fill.tree];
	const TTreeType &treeType = m_treeTypes[tree.treeType];
	const Real scale = tree.scale * varietyScale(tree);	// the drawn size only: tree.scale is saved
	const Real treeTop = (treeType.m_bounds.Center.Z + treeType.m_bounds.Radius) / treeType.m_modelScale;	// in the model's units
	const Vector3 loc = tree.location;
	const FoliagePlacement::TreeShade shade(loc.X, loc.Y, m_varietyBaked, m_enhancedTreesBaked);
	const Real theSin = tree.sin;
	const Real theCos = tree.cos;
	const Int numVertex = treeType.m_mesh->Peek_Model()->Get_Vertex_Count();
	const Vector3 *pVert = treeType.m_mesh->Peek_Model()->Get_Vertex_Array();
	const Vector2 *uvs = treeType.m_mesh->Peek_Model()->Get_UV_Array_By_Index(0);
	const auto &leafMask = treeType.m_leafMask;
	const bool leaves = m_leavesBaked && leafMask.size() == (size_t)numVertex;
	const bool needles = leaves && FoliagePlacement::coniferName(treeType.m_data->m_modelName.str());
	const unsigned *vecDiffuse = treeType.m_mesh->Peek_Model()->Get_Color_Array(0, false);

	const GlobalData::TerrainLighting *objectLighting = TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay];
	Vector3 lightRays[MAX_GLOBAL_LIGHTS];
	Int i;
	for (i=0; i<MAX_GLOBAL_LIGHTS; i++) {
		Vector3 lightDirection(objectLighting[i].lightPos.x, objectLighting[i].lightPos.y, objectLighting[i].lightPos.z);
		lightDirection.Normalize();
		lightRays[i].Set(-lightDirection.X, -lightDirection.Y, -lightDirection.Z);
	}

	UnsignedInt diffuse = 0;
	Real sunExposure = 0;
	if (fill.normals == NULL) {
		const Vector3 up(0.0f,0.0f,1.0f);
		diffuse = doLighting(&up, objectLighting, lightRays, &fill.emissive, 0xFFFFFFFF, sunExposure);
	}
	Real Uscale = treeType.m_tileWidth * (Real)TILE_PIXEL_EXTENT / (Real)m_textureWidth;
	Real Vscale = treeType.m_tileWidth * (Real)TILE_PIXEL_EXTENT / (Real)m_textureHeight;
	Real UOffset = treeType.m_textureOrigin.x/(Real)m_textureWidth;
	Real VOffset = treeType.m_textureOrigin.y/(Real)m_textureHeight;
	if (treeType.m_halfTile) {
		Uscale *= 0.5f;
		Vscale *= 0.5f;
		VOffset += (TILE_PIXEL_EXTENT/2) / (Real)m_textureHeight;
	}
	VertexFormatXYZNDUV1 *curVb = vertices + tree.firstIndex;
	for (i=0; i<numVertex; i++) {
		// Update the uv values.  The W3D models each have their own texture, and
		// we use one texture with all images in one, so we have to change the uvs to
		// match.
		Real U, V;
		U = uvs[i].U;
		V = uvs[i].V;

		if (U>1.0f) U=1.0f;
		if (U<0.0f) U=0.0f;
		if (V>1.0f) V=1.0f;
		if (V<0.0f) V=0.0f;

		curVb->u1 = U*Uscale + UOffset;
		curVb->v1 = V*Vscale + VOffset;
		Real x = pVert[i].X;
		Real y = pVert[i].Y;

		Vector3 vLoc;
		x += treeType.m_offset.X;
		y += treeType.m_offset.Y;
		vLoc.X = x*scale*theCos - y*scale*theSin;
		vLoc.Y = y*scale*theCos + x*scale*theSin;
		vLoc.Z = pVert[i].Z*scale*varietyHeight(tree);
		vLoc.Z += treeType.m_offset.Z;
		vLoc.X += vLoc.Z * tree.airSway.x;	// a falling tree too: it falls from the lean it had
		vLoc.Y += vLoc.Z * tree.airSway.y;

		if (tree.m_toppleState != TOPPLE_UPRIGHT) {
			Matrix3D::Transform_Vector(tree.m_mtx, vLoc, &vLoc);
		} else {
			if (tree.pushAside>0.0f) {
				vLoc.X += pVert[i].Z * tree.pushAside * tree.pushAsideCos * treeType.m_data->m_maxOutwardMovement;
				vLoc.Y += pVert[i].Z * tree.pushAside * tree.pushAsideSin* treeType.m_data->m_maxOutwardMovement;
			}
			vLoc.X += loc.X;
			vLoc.Y += loc.Y;
			vLoc.Z += loc.Z;
		}

		curVb->x = vLoc.X;
		curVb->y = vLoc.Y;
		curVb->z = vLoc.Z;
		curVb->nx = tree.swayType;
		curVb->ny = (1.0f - treeType.m_data->m_darkening*tree.pushAside) * (1.0f - tree.charring);
		curVb->nz = loc.Z;
		if (fill.normals) {
			const Vector3 &modelNormal = fill.normals[i];
			const Vector3 normal(modelNormal.X*theCos - modelNormal.Y*theSin,
				modelNormal.Y*theCos + modelNormal.X*theSin, modelNormal.Z);
			diffuse = doLighting(&normal, objectLighting, lightRays, &fill.emissive,
				vecDiffuse ? vecDiffuse[i] : 0xFFFFFFFF, sunExposure);
		}
		const Real height = (pVert[i].Z - treeType.m_minZ) * treeType.m_invHeight;
		const UnsignedInt lit = m_varietyBaked || m_enhancedTreesBaked ? shade.colour(diffuse, height, sunExposure) : diffuse;
		curVb->diffuse = snowColour(fill.snowy, lit, treeTop > 0.0f ? pVert[i].Z / treeTop : 0.0f);
		if (leaves && leafMask[i]) {
			curVb->diffuse = FoliagePlacement::Leaves::weights(curVb->diffuse,height,
				sqrtf(x*x+y*y),sunExposure,needles);
		}
		curVb++;
	}

	const Int numIndex = treeType.m_mesh->Peek_Model()->Get_Polygon_Count();
	const TriIndex *pPoly = treeType.m_mesh->Peek_Model()->Get_Polygon_Array();
	UnsignedShort *curIb = indices + fill.firstIndex;
	for (i=0; i<numIndex; i++) {
		*curIb++ = tree.firstIndex + pPoly[i].I;
		*curIb++ = tree.firstIndex + pPoly[i].J;
		*curIb++ = tree.firstIndex + pPoly[i].K;
	}
}
//=============================================================================
// W3DTreeBuffer::updateVertexBuffer
//=============================================================================
/** Writes the trees stepTrees moved into their own slots and nothing else.  It used to lock each
whole buffer, and on Direct3D 11 a static buffer's unlock copies and uploads every byte it locked:
about a megabyte a buffer, four buffers, for one bush a soldier walked through, and in a crowd that
was most passes.  stepTrees lists the trees it moved; each buffer takes one lock over the span its
moved trees cover, so a move is written once, by whichever pass comes first. */
//=============================================================================
void W3DTreeBuffer::updateVertexBuffer(void)
{
	if (!m_indexTree[0] || !m_vertexTree[0] || !m_initialized) {
		return;
	}
	Int lo[MAX_BUFFERS], hi[MAX_BUFFERS];
	Int bNdx;
	for (bNdx=0; bNdx<MAX_BUFFERS; bNdx++) {
		lo[bNdx] = MAX_TREE_VERTEX;
		hi[bNdx] = 0;
	}
	Int kept = 0;
	Int n;
	for (n=0; n<(Int)m_movedTrees.size(); n++) {
		TTree &tree = m_trees[m_movedTrees[n]];
		// Culled out or left out of the fill: the fill that next takes it in writes it as it stands then.
		if (!tree.visible || tree.bufferNdx<0) {
			tree.moved = false;
			continue;
		}
		const Int end = tree.firstIndex + tree.vertexCount;
		if (tree.firstIndex < lo[tree.bufferNdx]) lo[tree.bufferNdx] = tree.firstIndex;
		if (end > hi[tree.bufferNdx]) hi[tree.bufferNdx] = end;
		m_movedTrees[kept++] = m_movedTrees[n];
	}
	m_movedTrees.resize(kept);

	for (bNdx=0; bNdx<MAX_BUFFERS; bNdx++) {
		if (hi[bNdx] <= lo[bNdx]) {
			continue;
		}
		DX8VertexBufferClass::AppendLockClass lockVtxBuffer(m_vertexTree[bNdx], lo[bNdx], hi[bNdx]-lo[bNdx]);
		VertexFormatXYZNDUV1 *vb = (VertexFormatXYZNDUV1*)lockVtxBuffer.Get_Vertex_Array();
		// The lock fails when the device has gone out from under us: its trees wait for the next pass.
		if (vb == NULL) {
			m_anyPushChanged = true;
			continue;
		}
		for (n=0; n<(Int)m_movedTrees.size(); n++) {
			TTree &tree = m_trees[m_movedTrees[n]];
			if (tree.bufferNdx != bNdx) {
				continue;
			}
			tree.moved = false;
			const Int type = tree.treeType;
			const Int numVertex = tree.vertexCount;
			VertexFormatXYZNDUV1 *curVb = vb + (tree.firstIndex - lo[bNdx]);
			if (type<0) {
				// Sunk away.  Its triangles stay in the index buffer until the next fill, out where no view reaches.
				const Real OUT_OF_EVERY_VIEW = -1.0e6f;
				for (Int i=0; i<numVertex; i++) {
					curVb[i].x = curVb[i].y = curVb[i].z = OUT_OF_EVERY_VIEW;
				}
				continue;
			}
			const Vector3 *pVert = m_treeTypes[type].m_mesh->Peek_Model()->Get_Vertex_Array();

			const Real scale = tree.scale * varietyScale(tree);	// as the fill drew it
			const Vector3 loc = tree.location;
			const Real theSin = tree.sin;
			const Real theCos = tree.cos;
			for (Int i=0; i<numVertex; i++) {
				Real x = pVert[i].X;
				Real y = pVert[i].Y;

				Vector3 vLoc;
				x += m_treeTypes[type].m_offset.X;
				y += m_treeTypes[type].m_offset.Y;
				vLoc.X = x*scale*theCos - y*scale*theSin;
				vLoc.Y = y*scale*theCos + x*scale*theSin;
				vLoc.Z = pVert[i].Z*scale*varietyHeight(tree);
				vLoc.Z += m_treeTypes[type].m_offset.Z;
				vLoc.X += vLoc.Z * tree.airSway.x;
				vLoc.Y += vLoc.Z * tree.airSway.y;

				if (tree.m_toppleState != TOPPLE_UPRIGHT) {
					tree.m_mtx.Transform_Vector(tree.m_mtx, vLoc, &vLoc);
				} else {
					if (tree.pushAside>0.0f) {
						vLoc.X += pVert[i].Z * tree.pushAside * tree.pushAsideCos * m_treeTypes[type].m_data->m_maxOutwardMovement;
						vLoc.Y += pVert[i].Z * tree.pushAside * tree.pushAsideSin* m_treeTypes[type].m_data->m_maxOutwardMovement;
					}
					vLoc.X += loc.X;
					vLoc.Y += loc.Y;
					vLoc.Z += loc.Z;
				}

				curVb->x = vLoc.X;
				curVb->y = vLoc.Y;
				curVb->z = vLoc.Z;
				curVb->ny = (1.0f - m_treeTypes[type].m_data->m_darkening*tree.pushAside) * (1.0f - tree.charring);
				curVb++;
			}
		}
	}

	// what a failed lock left stays listed
	kept = 0;
	for (n=0; n<(Int)m_movedTrees.size(); n++) {
		if (m_trees[m_movedTrees[n]].moved) {
			m_movedTrees[kept++] = m_movedTrees[n];
		}
	}
	m_movedTrees.resize(kept);
}

//-----------------------------------------------------------------------------
//         Public Functions                                                
//-----------------------------------------------------------------------------

//=============================================================================
// W3DTreeBuffer::~W3DTreeBuffer
//=============================================================================
/** Destructor. Releases w3d assets. */
//=============================================================================
W3DTreeBuffer::~W3DTreeBuffer(void)
{
	putOutFires();
	freeTreeBuffers();
	REF_PTR_RELEASE(m_treeTexture);
	Int i;
	for (i=0; i<MAX_TYPES; i++) {
		REF_PTR_RELEASE(m_treeTypes[i].m_mesh);
	}
	if (m_shadow) {
		delete m_shadow;
		m_shadow = NULL;
	}
}

//=============================================================================
// W3DTreeBuffer::W3DTreeBuffer
//=============================================================================
/** Constructor. Sets m_initialized to true if it finds the w3d models it needs
for the trees. */
//=============================================================================
W3DTreeBuffer::W3DTreeBuffer(void)
{
	memset(this, sizeof(W3DTreeBuffer), 0);
	m_initialized = false;
	m_lightRefill = false;
	Int i;
	for	(i=0; i<MAX_BUFFERS; i++) {
		m_vertexTree[i] = NULL;
		m_indexTree[i] = NULL;
		m_curNumTreeVertices[i]=0;
		m_curNumTreeIndices[i]=0;
	}
	m_treeTexture = NULL;
	m_dwTreeVertexShader = 0;
	m_dwTreePixelShader = 0;
	// the memset above has its arguments the wrong way round and writes nothing, so anything
	// clearAllTrees releases has to be null before it is called
	m_numModelShadows = 0;
	m_numShadowTextures = 0;
	clearAllTrees();
	allocateTreeBuffers();
	m_initialized = true;
	m_curSwayVersion = -1;
	m_lastSwayFrame = 0xffffffff;	// so the first drawTrees always steps
	m_lastTreeStepFrame = 0xffffffff;

	m_shadow = NULL;

}


//=============================================================================
// W3DTreeBuffer::freeTreeBuffers
//=============================================================================
/** Frees the index and vertex buffers. */
//=============================================================================
void W3DTreeBuffer::freeTreeBuffers(void)
{
	Int i;
	for	(i=0; i<MAX_BUFFERS; i++) {
		REF_PTR_RELEASE(m_vertexTree[i]);
		REF_PTR_RELEASE(m_indexTree[i]);
	}
	
	if (m_dwTreePixelShader)
		m_dwTreePixelShader->Release();
	m_dwTreePixelShader = 0;

	if (m_dwTreeVertexShader)
		m_dwTreeVertexShader->Release();
	if (m_treeVertexDeclaration)
	{	m_treeVertexDeclaration->Release();
		m_treeVertexDeclaration=NULL;
	}
	m_dwTreeVertexShader = 0;
}

//=============================================================================
// W3DTreeBuffer::visitTreesTouched
//=============================================================================
/** Calls visit with the index of every tree within the unit's reach, until it answers FALSE. */
//=============================================================================
template <class Visit> void W3DTreeBuffer::visitTreesTouched(const Object *unit, Visit visit) const
{
	if (unit->isKindOf(KINDOF_IMMOBILE)) {
		// This is the initial positioning of the object, and we don't care. jba. [6/5/2003]
		return;
	}
	Real radius = unit->getGeometryInfo().getMajorRadius();
	if (unit->getGeometryInfo().getGeomType()==GEOMETRY_BOX) {
		if (radius>unit->getGeometryInfo().getMinorRadius()) {
			radius = unit->getGeometryInfo().getMinorRadius();
		}
	}
	// Value to assume for the tree radius.
#define TREE_RADIUS_APPROX 7.0f
	radius += TREE_RADIUS_APPROX;
	visitTreesWithin(*unit->getPosition(), radius, visit);
}

/** Calls visit with the index of every tree whose foot is within radius of pos, until it answers FALSE.
Only the trees in the area partition: those a unit can push or topple. */
template <class Visit> void W3DTreeBuffer::visitTreesWithin(const Coord3D &pos, Real radius, Visit visit) const
{
	Real x = pos.x-radius;
	Real y = pos.y-radius;
	if (x<m_bounds.lo.x) x = m_bounds.lo.x;
	if (y<m_bounds.lo.y) y = m_bounds.lo.y;
	if (x>m_bounds.hi.x) x = m_bounds.hi.x;
	if (y>m_bounds.hi.y) y = m_bounds.hi.y;
	Int xIndex = REAL_TO_INT_FLOOR ( (x/(m_bounds.hi.x-m_bounds.lo.x)) * (PARTITION_WIDTH_HEIGHT-0.1f) );
	Int yIndex = REAL_TO_INT_FLOOR ( (y/(m_bounds.hi.y-m_bounds.lo.y)) * (PARTITION_WIDTH_HEIGHT-0.1f) );
	DEBUG_ASSERTCRASH(xIndex>=0 && yIndex>=0 && xIndex<PARTITION_WIDTH_HEIGHT && yIndex<PARTITION_WIDTH_HEIGHT, ("Invalid range."));

	x = pos.x+radius;
	y = pos.y+radius;
	if (x<m_bounds.lo.x) x = m_bounds.lo.x;
	if (y<m_bounds.lo.y) y = m_bounds.lo.y;
	if (x>m_bounds.hi.x) x = m_bounds.hi.x;
	if (y>m_bounds.hi.y) y = m_bounds.hi.y;
	Int xMax = REAL_TO_INT_CEIL ( (x/(m_bounds.hi.x-m_bounds.lo.x)) * (PARTITION_WIDTH_HEIGHT-0.1f) );
	Int yMax = REAL_TO_INT_CEIL ( (y/(m_bounds.hi.y-m_bounds.lo.y)) * (PARTITION_WIDTH_HEIGHT-0.1f) );
	DEBUG_ASSERTCRASH(xMax>=0 && yMax>=0 && xMax<=PARTITION_WIDTH_HEIGHT && yMax<=PARTITION_WIDTH_HEIGHT, ("Invalid range."));
	Int i, j;
	for (i=xIndex; i<xMax; i++) {
		for (j=yIndex; j<yMax; j++) {
			Int treeNdx = m_areaPartition[i + PARTITION_WIDTH_HEIGHT*j];
			while (treeNdx != END_OF_PARTITION) {
				// paranoia [7/7/2003]
				if (treeNdx<0 || treeNdx>=m_numTrees) {
					DEBUG_CRASH(("Invalid index."));
					break;
				}
				if (m_trees[treeNdx].treeType<0) {
					treeNdx = m_trees[treeNdx].nextInPartition;
					continue;	//  Tree is deleted. [7/11/2003]
				}
				Coord3D delta;
				delta.set(m_trees[treeNdx].location.X, m_trees[treeNdx].location.Y, m_trees[treeNdx].location.Z );
				delta.sub(&pos);
				if (radius*radius>delta.lengthSqr() && !visit(treeNdx))
					return;
				treeNdx = m_trees[treeNdx].nextInPartition;
			}
		}
	}
}

//=============================================================================
// W3DTreeBuffer::touchesTree
//=============================================================================
Bool W3DTreeBuffer::touchesTree(const Object *unit) const
{
	Bool touches = FALSE;
	visitTreesTouched(unit, [&touches](Int) {
		touches = TRUE;
		return FALSE;
	});
	return touches;
}

//=============================================================================
// W3DTreeBuffer::unitMoved
//=============================================================================
/** Check to see if a unit collided with a tree/grass/bush. */
//=============================================================================
void W3DTreeBuffer::unitMoved(Object *unit)
{
	visitTreesTouched(unit, [this, unit](Int treeNdx) {
		const Coord3D pos = *unit->getPosition();
		const Bool canTopple = unit->getCrusherLevel() > 1;
		if (canTopple && m_treeTypes[m_trees[treeNdx].treeType].m_data->m_doTopple) {
			// Give a vector with direction to thing.
			Coord3D toppleVector;
			toppleVector.set(m_trees[treeNdx].location.X, m_trees[treeNdx].location.Y, 0);
			toppleVector.x -= pos.x;
			toppleVector.y -= pos.y;
			applyTopplingForce(m_trees+treeNdx, &toppleVector, 0, W3D_TOPPLE_OPTIONS_NONE);
		} else if (m_treeTypes[m_trees[treeNdx].treeType].m_data->m_framesToMoveOutward>1
				// a bush bending in the fog showed who walked past it
				&& BaseHeightMapRenderObjClass::isInSight(m_trees[treeNdx].location.X, m_trees[treeNdx].location.Y)) {
			pushAsideTree(m_trees[treeNdx].drawableID, &pos, unit->getUnitDirectionVector2D(), unit->getID());
		}
		return TRUE;
	});
}

//=============================================================================
// W3DTreeBuffer::swayUnderAircraft
//=============================================================================
void W3DTreeBuffer::swayUnderAircraft(const Coord3D &position, Real aircraftRadius)
{
	if (!TheGlobalData->m_useTreeSway) {
		return;
	}
	visitTreesWithin(position, FoliagePlacement::AIR_REACH, [this, &position, aircraftRadius](Int treeNdx) {
		TTree &tree = m_trees[treeNdx];
		if (tree.m_toppleState == TOPPLE_UPRIGHT) {
			Real leanX, leanY;
			FoliagePlacement::airPush(position.x - tree.location.X, position.y - tree.location.Y,
				position.z - tree.location.Z, aircraftRadius, leanX, leanY);
			tree.airSway.push(leanX, leanY);
		}
		return TRUE;
	});
}

void W3DTreeBuffer::allocateTreeBuffer(Int buffer)
{
	#ifdef USE_STATIC
		m_vertexTree[buffer]=NEW_REF(DX8VertexBufferClass,(DX8_FVF_XYZNDUV1,MAX_TREE_VERTEX+4,DX8VertexBufferClass::USAGE_DEFAULT));
		m_indexTree[buffer]=NEW_REF(DX8IndexBufferClass,(MAX_TREE_INDEX+4, DX8IndexBufferClass::USAGE_DEFAULT));
	#else
		m_vertexTree[buffer]=NEW_REF(DX8VertexBufferClass,(DX8_FVF_XYZNDUV1,MAX_TREE_VERTEX+4,DX8VertexBufferClass::USAGE_DYNAMIC));
		m_indexTree[buffer]=NEW_REF(DX8IndexBufferClass,(MAX_TREE_INDEX+4, DX8IndexBufferClass::USAGE_DYNAMIC));
	#endif
	m_curNumTreeVertices[buffer]=0;
	m_curNumTreeIndices[buffer]=0;
}

//=============================================================================
// W3DTreeBuffer::allocateTreeBuffers
//=============================================================================
/** Allocates the index and vertex buffers.  The FractalTrees option's extra ones wait for the fill. */
//=============================================================================
void W3DTreeBuffer::allocateTreeBuffers(void)
{
	for (Int buffer=0; buffer<STOCK_BUFFERS; buffer++) {
		allocateTreeBuffer(buffer);
	}
	// The buffers are new and empty.  After a device reset (BaseHeightMapRenderObjClass's
	// ReAcquireResources) nothing else asks for a refill: with the camera still, no tree changes
	// visibility, so the map stood without its trees and bushes until the view moved.
	m_anythingChanged = true;
	m_sunCullValid = FALSE;

		//shader decleration
	// DX8_FVF_XYZNDUV1
	RenderUInt32 Declaration[] =
	{
		D3DVSD_STREAM( 0 ),
		D3DVSD_REG( 0, D3DVSDT_FLOAT3 ),  // Position
		D3DVSD_REG( 1, D3DVSDT_FLOAT3 ),  // Normal
		D3DVSD_REG( 2, D3DVSDT_D3DCOLOR), // Diffuse color	
		D3DVSD_REG( 7, D3DVSDT_FLOAT2 ),  // Tex coord
		D3DVSD_END()
	};

	RenderResult hr;
	hr = W3DShaderManager::LoadAndCreateD3DVertexShader("shaders\\Trees.vso", &Declaration[0], &m_dwTreeVertexShader, &m_treeVertexDeclaration);
	if (Render_Failed(hr))
		return;

	hr = W3DShaderManager::LoadAndCreateD3DPixelShader("shaders\\Trees.pso", &m_dwTreePixelShader);
	if (Render_Failed(hr))
		return;
}

//=============================================================================
// W3DTreeBuffer::clearAllTrees
//=============================================================================
/** Removes all trees. */
//=============================================================================
void W3DTreeBuffer::clearAllTrees(void)
{
	Int j;
	for (j=0; j<m_numModelShadows; j++) {
		Int k;
		for (k=0; k<m_modelShadows[j].numMesh; k++) {
			REF_PTR_RELEASE(m_modelShadows[j].mesh[k]);
		}
	}
	m_numModelShadows = 0;
	for (j=0; j<m_numShadowTextures; j++) {
		REF_PTR_RELEASE(m_shadowTextures[j]);
	}
	m_numShadowTextures = 0;

	putOutFires();
	m_numTrees=0;
	m_alwaysVisibleTrees = -1;
	m_alwaysVertices = 0;
	m_alwaysIndices = 0;
	m_movedTrees.clear();
	m_bounds.lo.x = m_bounds.lo.y = 0;
	m_bounds.hi.x = m_bounds.hi.y = 1;
	REF_PTR_RELEASE(m_treeTexture);
	m_curNumTreeIndices[0]=0;
	m_anythingChanged = true;
	Int i;
	for (i=0; i<MAX_TYPES; i++) {
		REF_PTR_RELEASE(m_treeTypes[i].m_mesh);
	}
	for (i=0; i<PARTITION_WIDTH_HEIGHT*PARTITION_WIDTH_HEIGHT; i++) {
		m_areaPartition[i] = END_OF_PARTITION;
	}
	m_numTreeTypes = 0;
	m_grownVertices = 0;
	m_grownIndices = 0;
	m_fractalTrees = TheGlobalData && TheGlobalData->m_fractalTrees;
}

//=============================================================================
// W3DTreeBuffer::retypeTrees
//=============================================================================
/** The FractalTrees option was switched mid-match.  Every type is let go first, so the atlas holds one
look at a time.  Called at the render's sync point, like the rest of stepTrees. */
//=============================================================================
void W3DTreeBuffer::retypeTrees(void)
{
	std::vector<const W3DTreeDrawModuleData *> kinds(m_numTrees, nullptr);
	for (Int tree=0; tree<m_numTrees; tree++) {
		if (m_trees[tree].treeType >= 0) {
			kinds[tree] = m_treeTypes[m_trees[tree].treeType].m_data;
		}
	}
	for (Int type=0; type<m_numTreeTypes; type++) {
		REF_PTR_RELEASE(m_treeTypes[type].m_mesh);
	}
	m_numTreeTypes = 0;
	m_grownVertices = 0;
	m_grownIndices = 0;
	m_fractalTrees = TheGlobalData->m_fractalTrees;
	for (Int tree=0; tree<m_numTrees; tree++) {
		// the next fill writes each one whole; its old place in the buffers is another model's size
		m_trees[tree].moved = false;
		m_trees[tree].bufferNdx = -1;
		if (kinds[tree] == NULL) {
			continue;
		}
		const Int type = findTreeType(kinds[tree], m_trees[tree].location);
		m_trees[tree].treeType = type < 0 ? DELETED_TREE_TYPE : type;
		if (type >= 0) {
			placeBounds(m_trees[tree]);
		}
	}
	m_movedTrees.clear();
	m_needToUpdateTexture = true;
	m_anythingChanged = true;
	m_sunCullValid = false;
}

//=============================================================================
// W3DTreeBuffer::placeBounds
//=============================================================================
void W3DTreeBuffer::placeBounds(TTree &tree) const
{
	tree.bounds = m_treeTypes[tree.treeType].m_bounds;
	tree.bounds.Center *= tree.scale;
	tree.bounds.Radius *= tree.scale;
	tree.bounds.Center += tree.location;
}

//=============================================================================
// W3DTreeBuffer::removeTree
//=============================================================================
/** Removes a tree.  */
//=============================================================================
void W3DTreeBuffer::removeTree(DrawableID id)
{
	Int i;
	for (i=0; i<m_numTrees; i++) {
		if (m_trees[i].drawableID == id) {
			m_trees[i].location = Vector3(0,0,0);
			m_trees[i].treeType = DELETED_TREE_TYPE;
			// Translate the bounding sphere of the model.
			m_trees[i].bounds.Center = Vector3(0,0,0);
			m_trees[i].bounds.Radius = 1;
			m_anythingChanged = true;
		}
	}
}

//=============================================================================
// W3DTreeBuffer::removeTree
//=============================================================================
/** Removes any trees that would be under a building.  */
//=============================================================================
void W3DTreeBuffer::removeTreesForConstruction(const Coord3D* pos, const GeometryInfo& geom, Real angle )
{
	// Just iterate all trees, as even non-collidable ones get removed. jba. [7/11/2003]
	Int i;
	for (i=0; i<m_numTrees; i++) {				// small, height,							radius,									minor radius
		if (m_trees[i].treeType < 0) {
			continue; // already deleted. jba [7/11/2003]
		}
		GeometryInfo info(GEOMETRY_CYLINDER, false, 5*TREE_RADIUS_APPROX, 2*TREE_RADIUS_APPROX, 2*TREE_RADIUS_APPROX);
		Coord3D treePos;
		treePos.set(m_trees[i].location.X, m_trees[i].location.Y, m_trees[i].location.Z);
		if (ThePartitionManager->geomCollidesWithGeom( pos, geom, angle, &treePos, info, 0.0f)) {
			// remove it [7/11/2003]
			m_trees[i].treeType = DELETED_TREE_TYPE;
			m_anythingChanged = true;
		} 
	}
}


/// A -mod that paints one of EA's trees under the stock name.
static Bool modRecolours(const AsciiString &textureName)
{
	for (const char *folder : { TERRAIN_TGA_DIR_PATH, TGA_DIR_PATH }) {
		AsciiString path;
		path.format("%s%s", folder, textureName.str());
		Bool inModArchive = FALSE;
		if (TheFileSystem->modLooseFile(path, &inModArchive).isNotEmpty() || inModArchive) {
			return TRUE;
		}
	}
	return FALSE;
}

//=============================================================================
// W3DTreeBuffer::addTreeTypes
//=============================================================================
/** Adds a type of tree (model & texture). */
//=============================================================================
//
// Every failure below returns -1, which is what addTree's "if (treeType<0)" already reads as "do
// not add this tree".  They used to return 0: a valid index, and when the failing type was the
// first one on the map, an index at a slot whose m_data was still null.  The tree was added anyway
// and put in the area partition, and the first unit to drive within its radius dereferenced that
// null in unitMoved - the access violation at 0x10 (m_framesToMoveOutward) a player hit with the
// base game's W3D.big not loaded, so every tree model on the map was missing.
//=============================================================================
Int W3DTreeBuffer::addTreeType(const W3DTreeDrawModuleData *data, Int fractalVariant)
{
	if (m_numTreeTypes>=MAX_TYPES) {
		DEBUG_CRASH(("Too many kinds of trees in map.  Reduce kinds of trees, or raise tree limit. jba."));
		return -1;
	}
	m_needToUpdateTexture = true;

	m_treeTypes[m_numTreeTypes].m_mesh = NULL;

	AsciiString modelName = data->m_modelName;
	AsciiString textureName = data->m_textureName;
	const FoliagePlacement::FractalKind *fractal = fractalVariant == STOCK_MODEL ? NULL : FoliagePlacement::fractalKind(modelName.str());
	if (fractal) {
		modelName.format("Fractal%s%d", fractal->shape, fractalVariant);
		textureName.format("Fractal%s", data->m_textureName.str());
		AsciiString texturePath;
		texturePath.format("%s%s", TGA_DIR_PATH, textureName.str());
		if (!TheFileSystem->doesFileExist(texturePath.str()) || modRecolours(data->m_textureName)) {
			return -1;	// a mod's own colours for one of EA's models: the caller draws the mod's tree
		}
	}

	RenderObjClass *robj=WW3DAssetManager::Get_Instance()->Create_Render_Obj(modelName.str());

	if (robj==NULL) {
		DEBUG_CRASH(("Unable to find model for tree %s\n", modelName.str()));
		return -1;
	}
	AABoxClass box;

	robj->Get_Obj_Space_Bounding_Box(box);
	Vector3 offset(0,0,0);
	if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD) {
		RenderObjClass *hlod = robj;
		robj = hlod->Get_Sub_Object(0);
		// An HLOD with nothing in it answers this with NULL, and the bone transform below read
		// straight off it.  The model comes out of a big file the player supplies, so an empty one
		// is a thing that arrives rather than a thing that cannot happen.
		if (robj==NULL) {
			DEBUG_CRASH(("Tree %s is an empty hierarchy.\n", modelName.str()));
			REF_PTR_RELEASE(hlod);
			return -1;
		}
		const Matrix3D xfm = robj->Get_Bone_Transform(0);
		xfm.Get_Translation(&offset);
		REF_PTR_RELEASE(hlod);
	}

	if (robj->Class_ID() == RenderObjClass::CLASSID_MESH) {
		m_treeTypes[m_numTreeTypes].m_mesh = (MeshClass*)robj;
	} else {
		// m_mesh takes over the reference Create_Render_Obj (or Get_Sub_Object) handed us; every
		// other class walks out of this function and has to give it back.  A map full of trees the
		// asset manager answers with the wrong class leaked one render object per tree, because
		// addTreeType is called again for every instance of a type that never got added.
		REF_PTR_RELEASE(robj);
	}

	DEBUG_LOG(("TREETYPE %d: %s\n", m_numTreeTypes, modelName.str()));

	if (m_treeTypes[m_numTreeTypes].m_mesh==NULL) {
		DEBUG_CRASH(("Tree %s is not simple mesh. Tell artist to re-export. Don't Ignore!!!\n", modelName.str()));
		return -1;
	}

	Int numVertex = m_treeTypes[m_numTreeTypes].m_mesh->Peek_Model()->Get_Vertex_Count();
	Vector3 *pVert = m_treeTypes[m_numTreeTypes].m_mesh->Peek_Model()->Get_Vertex_Array();

	// Use the actual crown height. A bounding sphere overestimates it on wide palms.
	Real low = numVertex ? pVert[0].Z : 0, high = low;
	for (Int i = 1; i < numVertex; ++i) {
		low = min(low, pVert[i].Z);
		high = max(high, pVert[i].Z);
	}
	m_treeTypes[m_numTreeTypes].m_minZ = low;
	m_treeTypes[m_numTreeTypes].m_invHeight = high > low ? 1.f / (high - low) : 0.f;

	const Matrix3D xfm = m_treeTypes[m_numTreeTypes].m_mesh->Get_Transform();
	SphereClass bounds(pVert, numVertex);
	bounds.Center += offset;
	const Real modelScale = fractal ? fractal->height / FoliagePlacement::FRACTAL_TREE_HEIGHT : 1.0f;
	bounds.Center *= modelScale;
	bounds.Radius *= modelScale;
	m_treeTypes[m_numTreeTypes].m_modelScale = modelScale;
	m_treeTypes[m_numTreeTypes].m_fractalVariant = fractalVariant;
	m_treeTypes[m_numTreeTypes].m_bounds = bounds;
	m_treeTypes[m_numTreeTypes].m_textureOrigin.x = 0;
	m_treeTypes[m_numTreeTypes].m_textureOrigin.y = 0;
	m_treeTypes[m_numTreeTypes].m_data = data;
	m_treeTypes[m_numTreeTypes].m_textureName = textureName;
	m_treeTypes[m_numTreeTypes].m_offset = offset;
	m_treeTypes[m_numTreeTypes].m_shadowSize = modelScale * (box.Extent.X + box.Extent.Y); // Average extent * 2. jba.
	m_treeTypes[m_numTreeTypes].m_doShadow = data->m_doShadow;
	m_numTreeTypes++;
	return m_numTreeTypes-1;
}

//=============================================================================
// W3DTreeBuffer::addTree
//=============================================================================
/** Adds a tree.  Name is the W3D model name, supported models are
ALPINE, DECIDUOUS and SHRUB. */
//=============================================================================
void W3DTreeBuffer::addTree(DrawableID id, Coord3D location, Real scale, Real angle,
								Real randomScaleAmount, const W3DTreeDrawModuleData *data)
{
	if (m_numTrees >= MAX_TREES) {
		return;
	}
	if (!m_initialized) {
		return;
	}
	Real randomScale = GameClientRandomValueReal( 1.0f - randomScaleAmount, 1.0f+ randomScaleAmount );
	if (randomScaleAmount>0.0f) {
		// Randomizes the scale and orientation of trees.
		scale *= randomScale;
	}
	//
	// swayType is a vertex shader constant index counted from c8, and c8 itself is the all-zero
	// "no sway" slot - the ten real ones are c9 to c18.  So the range is 1..MAX_SWAY_TYPES, which
	// is what updateSway rolls when the breeze changes; this one rolled 0..MAX_SWAY_TYPES-1, and a
	// tree that drew a zero stood perfectly still.  One tree in ten, until the next breeze change.
	//
	const Int swayType = 1+GameClientRandomValue(0, MAX_SWAY_TYPES-1);
	insertTree(id, location, scale, angle, swayType, data, TRUE);
}

//=============================================================================
// W3DTreeBuffer::addSceneryTree
//=============================================================================
/** A tree the terrain skirt stands past the map's edge: no drawable, never pushed, toppled or saved,
its sway given rather than rolled.  FALSE once the buffer or, drawn whole, its vertex budget is full,
or the type would not load. */
//=============================================================================
Bool W3DTreeBuffer::addSceneryTree(Coord3D location, Real scale, Real angle, Int swayType,
	const W3DTreeDrawModuleData *data)
{
	if (m_numTrees >= MAX_TREES || !m_initialized || data == NULL) {
		return FALSE;
	}
	const Int tree = insertTree(INVALID_DRAWABLE_ID, location, scale, angle,
		1 + (swayType % MAX_SWAY_TYPES + MAX_SWAY_TYPES) % MAX_SWAY_TYPES, data, FALSE);
	if (tree < 0) {
		return FALSE;
	}
	if (m_alwaysVisible) {
		// every tree goes in the buffers at once, so they have to hold them all, a buffer kept spare
		// for what each buffer's last break wastes
		const MeshModelClass *model = m_treeTypes[m_trees[tree].treeType].m_mesh->Peek_Model();
		const Int vertices = model->Get_Vertex_Count(), indices = 3*model->Get_Polygon_Count();
		if (m_alwaysVertices + vertices > (usableBuffers()-1)*MAX_TREE_VERTEX
			|| m_alwaysIndices + indices > (usableBuffers()-1)*MAX_TREE_INDEX) {
			m_numTrees--;
			return FALSE;
		}
		m_alwaysVertices += vertices;
		m_alwaysIndices += indices;
		// in now: the cull that would set it runs only on a sun pass or a camera move
		m_trees[tree].visible = true;
		m_anythingChanged = true;
	}
	return TRUE;
}

const W3DTreeDrawModuleData *W3DTreeBuffer::getTreeData(Int i, Vector3 *location) const
{
	if (i < 0 || i >= m_numTrees || m_trees[i].treeType < 0 || m_trees[i].m_toppleState != TOPPLE_UPRIGHT) {
		return NULL;
	}
	*location = m_trees[i].location;
	return m_treeTypes[m_trees[i].treeType].m_data;
}

Bool W3DTreeBuffer::roomToGrow(void) const
{
	const Int buffers = m_alwaysVisible ? GROWN_SCENERY_BUFFERS : GROWN_BUFFERS;
	return m_grownVertices < buffers*MAX_TREE_VERTEX && m_grownIndices < buffers*MAX_TREE_INDEX;
}

Int W3DTreeBuffer::findTreeType(const W3DTreeDrawModuleData *data, const Vector3 &location)
{
	const auto findOrAdd = [this, data](Int fractalVariant) {
		for (Int i=0; i<m_numTreeTypes; i++) {
			if (m_treeTypes[i].m_fractalVariant == fractalVariant &&
					m_treeTypes[i].m_data->m_modelName.compareNoCase(data->m_modelName)==0 &&
					m_treeTypes[i].m_data->m_textureName.compareNoCase(data->m_textureName)==0) {
				return i;
			}
		}
		return addTreeType(data, fractalVariant);
	};
	if (m_fractalTrees && roomToGrow() && FoliagePlacement::fractalKind(data->m_modelName.str())) {
		const Int grown = findOrAdd(FoliagePlacement::fractalVariant(location.X, location.Y));
		if (grown >= 0) {
			const MeshModelClass *model = m_treeTypes[grown].m_mesh->Peek_Model();
			m_grownVertices += model->Get_Vertex_Count();
			m_grownIndices += 3 * model->Get_Polygon_Count();
			return grown;
		}
	}
	return findOrAdd(STOCK_MODEL);	// a grown model that would not load leaves the map its own
}

Int W3DTreeBuffer::insertTree(DrawableID id, Coord3D location, Real scale, Real angle, Int swayType,
	const W3DTreeDrawModuleData *data, Bool partition)
{
	const Int treeType = findTreeType(data, Vector3(location.x, location.y, location.z));
	if (treeType<0) {
		return -1;
	}
	if (partition && (data->m_framesToMoveOutward > 2 || data->m_doTopple)) {
		// Trees/grass that topples or gets pushed aside (outward) gets put in the area partition. jba [7/7/2003]
		Short bucket = getPartitionBucket(location);
		m_trees[m_numTrees].nextInPartition = m_areaPartition[bucket];
		m_areaPartition[bucket] = m_numTrees;
	} else {
		m_trees[m_numTrees].nextInPartition = END_OF_PARTITION;
	}

	m_trees[m_numTrees].sin = WWMath::Sin(angle);
	m_trees[m_numTrees].cos = WWMath::Cos(angle);
	m_trees[m_numTrees].scale = scale;
	m_trees[m_numTrees].location = Vector3(location.x, location.y, location.z);
	m_trees[m_numTrees].treeType = treeType;
	placeBounds(m_trees[m_numTrees]);
	// Initially set it invisible.  cull will update it's visiblity flag.
	m_trees[m_numTrees].visible = false;
	m_trees[m_numTrees].drawableID = id;

	m_trees[m_numTrees].firstIndex = 0;
	m_trees[m_numTrees].bufferNdx = -1;
	m_trees[m_numTrees].moved = false;
	m_trees[m_numTrees].swayType = swayType;
	m_trees[m_numTrees].pushAside = 0;
	m_trees[m_numTrees].lastFrameUpdated = 0;
	m_trees[m_numTrees].pushAsideSource = INVALID_ID;
	m_trees[m_numTrees].pushAsideDelta = 0;
	m_trees[m_numTrees].pushAsideCos = 1;
	m_trees[m_numTrees].pushAsideSin = 1;
	m_trees[m_numTrees].m_toppleState = TOPPLE_UPRIGHT;
	m_trees[m_numTrees].snowState = -1;
	m_trees[m_numTrees].burnStart = 0;
	m_trees[m_numTrees].burnAge = 0;
	m_trees[m_numTrees].burnTotal = 0;
	m_trees[m_numTrees].fireSystem = INVALID_PARTICLE_SYSTEM_ID;
	m_trees[m_numTrees].emberSystem = INVALID_PARTICLE_SYSTEM_ID;
	m_trees[m_numTrees].smokeSystem = INVALID_PARTICLE_SYSTEM_ID;
	m_trees[m_numTrees].charring = 0.0f;
	m_trees[m_numTrees].airSway = FoliagePlacement::AirSway();
	m_trees[m_numTrees].burnGeneration = 0;
	m_trees[m_numTrees].burnt = false;
	m_trees[m_numTrees].fireSeen = false;
	return m_numTrees++;
}

//=============================================================================
// W3DTreeBuffer::updateTreePosition
//=============================================================================
/** Updates a tree's position */
//=============================================================================
Bool W3DTreeBuffer::updateTreePosition(DrawableID id, Coord3D location, Real angle)
{
	Int i;
	for (i=0; i<m_numTrees; i++) {
		if (m_trees[i].drawableID == id) {
			m_trees[i].location = Vector3(location.x, location.y, location.z);
			m_trees[i].sin = WWMath::Sin(angle);
			m_trees[i].cos = WWMath::Cos(angle);
			placeBounds(m_trees[i]);
			m_anythingChanged = true;
			return true;
		}
	}
	return false;
}

//=============================================================================
// W3DTreeBuffer::pushAsideTree
//=============================================================================
/** Push sideways tree or grass. */
//=============================================================================
void W3DTreeBuffer::pushAsideTree(DrawableID id, const Coord3D *pusherPos, 
																	const Coord3D *pusherDirection, ObjectID pusherID )
{
	Int i;
	for (i=0; i<m_numTrees; i++) {
		if (m_trees[i].drawableID == id) {
			UnsignedInt lastFrame = m_trees[i].lastFrameUpdated;
			m_trees[i].lastFrameUpdated = TheGameLogic->getFrame();
			if(m_trees[i].pushAsideSource == pusherID) {
				if (m_trees[i].lastFrameUpdated - lastFrame < ConvertRetailFrames(3u))
					return; // already pushing. [5/28/2003]
			}

			if(m_trees[i].pushAside != 0.0f) {
				return; // already pushing. [5/28/2003]
			}
			m_trees[i].pushAsideSource = pusherID;
			Coord3D delta;
			delta.set(m_trees[i].location.X, m_trees[i].location.Y, m_trees[i].location.Z);
			delta.sub(pusherPos);

			if (pusherDirection->x*delta.y - pusherDirection->y*delta.x > 0.0f) {
				m_trees[i].pushAsideCos = -pusherDirection->y;
				m_trees[i].pushAsideSin = pusherDirection->x;
			} else {
				m_trees[i].pushAsideCos = pusherDirection->y;
				m_trees[i].pushAsideSin = -pusherDirection->x;
			}
			m_anyPushChanged = true;
			m_trees[i].pushAsideDelta = 1.0f/(Real)m_treeTypes[m_trees[i].treeType].m_data->m_framesToMoveOutward;
		}
	}
}

//=============================================================================
// W3DTreeBuffer::addShadowTexture
//=============================================================================
/** Finds this texture in the shadow list, adding it if it is new.  The list is what the shadow pass
batches by: every palm on the map is two meshes and two textures, so a hundred of them cost two
draw calls and not two hundred. */
//=============================================================================
Int W3DTreeBuffer::addShadowTexture(TextureClass *tex)
{
	Int i;
	for (i=0; i<m_numShadowTextures; i++) {
		if (m_shadowTextures[i] == tex) {
			return i;
		}
	}
	if (m_numShadowTextures >= MAX_SHADOW_TEXTURES) {
		return -1;
	}
	m_shadowTextures[m_numShadowTextures] = NULL;
	REF_PTR_SET(m_shadowTextures[m_numShadowTextures], tex);
	return m_numShadowTextures++;
}

//=============================================================================
// W3DTreeBuffer::addModelShadow
//=============================================================================
/** Takes over the shadow of a tree the map placed as a real object.  The meshes are held with a
reference and their world transforms copied, because these things never move; the drawable can die
without leaving anything dangling here, and removeModelShadow is what actually forgets it.

Returns FALSE when there is nothing usable, and the caller then leaves the model with the round
decal the template asked for. */
//=============================================================================
Bool W3DTreeBuffer::addModelShadow(DrawableID id, RenderObjClass *robj)
{
	if (!m_initialized || robj == NULL || m_numModelShadows >= MAX_MODEL_SHADOWS) {
		return false;
	}

	TModelShadow &ms = m_modelShadows[m_numModelShadows];
	ms.drawableID = id;
	ms.numMesh = 0;
	ms.visible = false;

	// the top LOD is the model as it stands closest to the camera, which is the shape worth casting
	// (W3D keeps its levels coarsest first)
	Int subCount = 1;
	Int top = 0;
	Bool isHLod = robj->Class_ID() == RenderObjClass::CLASSID_HLOD;
	if (isHLod) {
		top = ((HLodClass *)robj)->Get_LOD_Count() - 1;
		subCount = ((HLodClass *)robj)->Get_Lod_Model_Count(top);
	}

	Int i;
	for (i=0; i<subCount && ms.numMesh<4; i++) {
		RenderObjClass *sub = isHLod ? ((HLodClass *)robj)->Peek_Lod_Model(top, i) : robj;
		if (sub == NULL || sub->Class_ID() != RenderObjClass::CLASSID_MESH) {
			continue;
		}
		MeshClass *mesh = (MeshClass *)sub;
		//a skinned mesh is deformed by its bones every frame and its vertex array is not where it
		//stands; nothing that casts one of these shadows is animated, so skip it rather than
		//lay the bind pose on the ground
		if (mesh->Peek_Model() == NULL || mesh->Peek_Model()->Get_Flag(MeshGeometryClass::SKIN)) {
			continue;
		}
		if (mesh->Peek_Model()->Get_Vertex_Count() < 3) {
			continue;
		}

		TextureClass *tex = NULL;
		MaterialInfoClass *matInfo = mesh->Get_Material_Info();
		if (matInfo) {
			if (matInfo->Texture_Count() > 0) {
				tex = matInfo->Peek_Texture(0);
			}
			REF_PTR_RELEASE(matInfo);
		}
		//no texture means no alpha, and the shape of a leafy sheet is entirely in its alpha
		if (tex == NULL) {
			continue;
		}
		Int texNdx = addShadowTexture(tex);
		if (texNdx < 0) {
			continue;
		}

		ms.mesh[ms.numMesh] = NULL;
		REF_PTR_SET(ms.mesh[ms.numMesh], mesh);
		ms.texNdx[ms.numMesh] = texNdx;
		ms.numMesh++;
	}

	if (ms.numMesh == 0) {
		return false;
	}

	//
	// No transform and no position are read here.  This runs while the drawable is being built, and
	// the object is not standing anywhere yet: the render object still reports its object-space
	// bounds around the origin.  The meshes are held with a reference, so where they stand is asked
	// of them every frame instead.
	//
	ms.baseZ = 0.0f;
	ms.visible = false;
	m_numModelShadows++;
	return true;
}

//=============================================================================
// W3DTreeBuffer::removeModelShadow
//=============================================================================
/** Forgets a model shadow.  The list is packed by moving the last entry into the hole, since
nothing here cares what order they are in. */
//=============================================================================
void W3DTreeBuffer::removeModelShadow(DrawableID id)
{
	Int i;
	for (i=0; i<m_numModelShadows; i++) {
		if (m_modelShadows[i].drawableID != id) {
			continue;
		}
		Int k;
		for (k=0; k<m_modelShadows[i].numMesh; k++) {
			REF_PTR_RELEASE(m_modelShadows[i].mesh[k]);
		}
		m_numModelShadows--;
		if (i != m_numModelShadows) {
			m_modelShadows[i] = m_modelShadows[m_numModelShadows];
		}
		m_modelShadows[m_numModelShadows].numMesh = 0;
		return;
	}
}

//=============================================================================
// W3DTreeBuffer::drawModelShadows
//=============================================================================
/** Lays the object trees' triangles on the ground, the same way the batched trees are laid: every
vertex slides along the sun by its own height and drops to the model's base.  These are done on the
CPU rather than in Trees.vso because they are not in the tree vertex buffer and there are few of
them on screen at once - a palm is forty vertices.

Colour comes from the vertex, not the texture, so the ground gets shade and not a picture of a
palm; alpha comes from the texture, so the gaps between the fronds are gaps in the shadow. */
//=============================================================================
Int W3DTreeBuffer::drawModelShadowCasters(RenderInfoClass &sunInfo, const SunShadowCasterCull &cull)
{
	Int drawn = 0;
	for (Int i=0; i<m_numModelShadows; ++i) {
		TModelShadow &model = m_modelShadows[i];
		Bool cast = FALSE;
		for (Int k=0; k<model.numMesh; ++k) {
			MeshClass *mesh = model.mesh[k];
			if (mesh->Is_Not_Hidden_At_All() && !sunInfo.Camera.Cull_Sphere(mesh->Get_Bounding_Sphere())
				&& cull.Visible(mesh->Get_Bounding_Sphere())) {
				mesh->Render(sunInfo);
				cast = TRUE;
			}
		}
		if (cast) ++drawn;
	}
	return drawn;
}

void W3DTreeBuffer::drawModelShadows(CameraClass *camera, Real stretchX, Real stretchY)
{
	if (m_numModelShadows == 0 || m_numShadowTextures == 0) {
		return;
	}

	Int i, t;
	Int numVisible = 0;
	for (i=0; i<m_numModelShadows; i++) {
		TModelShadow &ms = m_modelShadows[i];
		ms.visible = false;
		ms.baseZ = 0.0f;
		Int k;
		for (k=0; k<ms.numMesh; k++) {
			//the meshes are where the object stands now, which is the only place this is known.  The
			//cached box never asks whether the transform moved: a sub-mesh takes its HLod's transform
			//only when something validates it, and a palm placed after a draw had already cached its
			//box at the origin kept that box, and its shadow stayed culled, for the whole match
			ms.mesh[k]->Get_Transform();
			const AABoxClass &box = ms.mesh[k]->Get_Bounding_Box();
			Real bottom = box.Center.Z - box.Extent.Z;
			if (k == 0 || bottom < ms.baseZ) {
				ms.baseZ = bottom;
			}
			if (!ms.visible && (camera == NULL || !camera->Cull_Sphere(ms.mesh[k]->Get_Bounding_Sphere()))) {
				ms.visible = true;
			}
		}
		//and when its shadow can reach the screen, not only its trunk: one standing just past the edge
		//lays its shadow in view, and culling by the trunk took that out all at once
		for (k=0; k<ms.numMesh && !ms.visible; k++) {
			ms.visible = shadowCanReachView(camera->Get_Frustum(), ms.mesh[k]->Get_Bounding_Sphere(), ms.baseZ,
				stretchX, stretchY);
		}
		if (ms.visible) {
			numVisible++;
		}
	}
	if (numVisible == 0) {
		return;
	}

	const UnsignedInt shadowDiffuse = (UnsignedInt)TREE_SHADOW_ALPHA << 24;

	//
	// The world transform is the caller's, the terrain's own, and it is left alone: these vertices
	// are built in world space exactly like the batched trees', which lean on the same thing.
	// Setting an identity here would hand the tree pass below the wrong matrix, since it reads the
	// world transform back out of the device to build its own.
	//
	VertexMaterialClass *vmat = VertexMaterialClass::Get_Preset(VertexMaterialClass::PRELIT_DIFFUSE);
	DX8Wrapper::Set_Material(vmat);
	REF_PTR_RELEASE(vmat);
	DX8Wrapper::Set_Shader(modelShadowShader);
	DX8Wrapper::Set_Texture(1, NULL);

	for (t=0; t<m_numShadowTextures; t++) {
		//two passes over the list: the dynamic buffers have to be asked for an exact size
		Int numVertex = 0;
		Int numIndex = 0;
		for (i=0; i<m_numModelShadows; i++) {
			if (!m_modelShadows[i].visible) {
				continue;
			}
			Int k;
			for (k=0; k<m_modelShadows[i].numMesh; k++) {
				if (m_modelShadows[i].texNdx[k] != t) {
					continue;
				}
				MeshModelClass *model = m_modelShadows[i].mesh[k]->Peek_Model();
				if (numVertex + model->Get_Vertex_Count() > MAX_SHADOW_BATCH_VERTEX) {
					continue;
				}
				numVertex += model->Get_Vertex_Count();
				numIndex += 3*model->Get_Polygon_Count();
			}
		}
		if (numVertex == 0 || numIndex == 0) {
			continue;
		}

		//DynamicVBAccessClass hands out one format and one only, and asserts on it in a debug build;
		//in Release a mismatch is silent and every vertex comes out of the buffer at the wrong stride
		DynamicVBAccessClass vbAccess(BUFFER_TYPE_DYNAMIC_DX8, DX8_FVF_XYZNDUV2, numVertex);
		DynamicIBAccessClass ibAccess(BUFFER_TYPE_DYNAMIC_DX8, numIndex);
		{
			DynamicVBAccessClass::WriteLockClass vbLock(&vbAccess);
			DynamicIBAccessClass::WriteLockClass ibLock(&ibAccess);
			VertexFormatXYZNDUV2 *vb = vbLock.Get_Formatted_Vertex_Array();
			UnsignedShort *ib = ibLock.Get_Index_Array();
			if (vb == NULL || ib == NULL) {
				continue;
			}

			Int curVertex = 0;
			Int curIndex = 0;
			for (i=0; i<m_numModelShadows; i++) {
				if (!m_modelShadows[i].visible) {
					continue;
				}
				Int k;
				for (k=0; k<m_modelShadows[i].numMesh; k++) {
					if (m_modelShadows[i].texNdx[k] != t) {
						continue;
					}
					MeshModelClass *model = m_modelShadows[i].mesh[k]->Peek_Model();
					Int meshVerts = model->Get_Vertex_Count();
					Int meshPolys = model->Get_Polygon_Count();
					if (curVertex + meshVerts > numVertex || curIndex + 3*meshPolys > numIndex) {
						continue;
					}
					const Vector3 *pVert = model->Get_Vertex_Array();
					const Vector2 *uvs = model->Get_UV_Array_By_Index(0);
					const TriIndex *pPoly = model->Get_Polygon_Array();
					if (pVert == NULL || uvs == NULL || pPoly == NULL) {
						continue;
					}
					const Matrix3D &xform = m_modelShadows[i].mesh[k]->Get_Transform();
					Real baseZ = m_modelShadows[i].baseZ;

					Int v;
					Int startVertex = curVertex;
					for (v=0; v<meshVerts; v++) {
						Vector3 world;
						Matrix3D::Transform_Vector(xform, pVert[v], &world);
						Real height = world.Z - baseZ;
						if (height < 0.0f) {
							height = 0.0f;
						}
						Real landX = world.X + height*stretchX;
						Real landY = world.Y + height*stretchY;
						//
						// The batched trees lie on a flat plane at the tree's own base, and on a
						// slope half of that plane ends up under the ground.  Here the vertices are
						// being built one at a time on the CPU anyway, so each one can ask the
						// terrain how high it is where it lands, and the shadow follows the hill.
						//
						Real groundZ = TheTerrainRenderObject != NULL
														? TheTerrainRenderObject->getHeightMapHeight(landX, landY, NULL)
														: baseZ;
						vb[curVertex].x = landX;
						vb[curVertex].y = landY;
						vb[curVertex].z = groundZ + TREE_SHADOW_LIFT;
						vb[curVertex].nx = 0.0f;
						vb[curVertex].ny = 0.0f;
						vb[curVertex].nz = 1.0f;
						vb[curVertex].diffuse = shadowDiffuse;
						vb[curVertex].u1 = uvs[v].U;
						vb[curVertex].v1 = uvs[v].V;
						vb[curVertex].u2 = 0.0f;
						vb[curVertex].v2 = 0.0f;
						curVertex++;
					}
					for (v=0; v<meshPolys; v++) {
						ib[curIndex++] = startVertex + pPoly[v].I;
						ib[curIndex++] = startVertex + pPoly[v].J;
						ib[curIndex++] = startVertex + pPoly[v].K;
					}
				}
			}
			numVertex = curVertex;
			numIndex = curIndex;
		}
		if (numIndex == 0) {
			continue;
		}

		DX8Wrapper::Set_Texture(0, m_shadowTextures[t]);
		DX8Wrapper::Set_Index_Buffer(ibAccess, 0);
		DX8Wrapper::Set_Vertex_Buffer(vbAccess);
		DX8Wrapper::Draw_Triangles(0, numIndex/3, 0, numVertex);
	}

	DX8Wrapper::Invalidate_Cached_Render_States();
}

//=============================================================================
// W3DTreeBuffer::drawTreeBuffers
//=============================================================================
/** Draws every buffer that has anything in it, either as the trees themselves or, with the vertex
shader's constants set to flatten them, as their shadows.  The vertex and index buffers are the
same ones both times - a tree's shadow is that tree's triangles. */
//=============================================================================
void W3DTreeBuffer::drawTreeBuffers(Bool shadowPass, Bool sunPass)
{
	LPDIRECT3DDEVICE9 dev = DX8Wrapper::_Get_D3D_Device();
	if (!dev) {
		return;
	}
	Int bNdx;
	for (bNdx=0;bNdx<MAX_BUFFERS; bNdx++) {
		if (m_curNumTreeIndices[bNdx]==0) {
			break;
		}
		DX8Wrapper::Set_Index_Buffer(m_indexTree[bNdx],0);
		DX8Wrapper::Set_Vertex_Buffer(m_vertexTree[bNdx]);
		// Render the waving grass
		DX8Wrapper::Apply_Render_State_Changes();
		if (m_dwTreeVertexShader) {
			// D3D8 carried the vertex declaration beside the shader and SetVertexShader bound
			// both.  D3D9 split them, and a shader whose dcl_ inputs have no matching element in
			// whatever declaration is currently bound reads zero out of them.  The FVF the vertex
			// buffer sets has no blend weight and no blend indices, which is where Trees.vso keeps
			// the tree's base height, its sway type and its lit colour: without this the trees draw
			// unswayed and black, their shadows draw unflattened on top of them, and the buffer,
			// the draw call and the matrix all look right while it happens.
			dev->SetVertexDeclaration(m_treeVertexDeclaration);
			DX8Wrapper::Set_Vertex_Shader(m_dwTreeVertexShader);
			DX8Wrapper::Set_DX8_Texture_Stage_State(0,  D3DTSS_TEXCOORDINDEX, 0);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_TEXCOORDINDEX, 1);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_TEXTURETRANSFORMFLAGS, D3DTTFF_DISABLE);
		}
		if (shadowPass) {
			//
			// A shadow has no colour of its own: the texture says where a leaf is, the texture
			// factor says how dark to paint the ground there.  Taking the colour from the vertices
			// instead would paint the tree's own lit greens flat on the grass.
			//
			// These go in behind DX8Wrapper's back, the way the shroud stage above does, so the
			// caller ends drawing with Invalidate_Cached_Render_States.
			//
			DX8Wrapper::Set_DX8_Render_State(D3DRS_TEXTUREFACTOR, (D3DCOLOR)(TREE_SHADOW_ALPHA<<24));
			//
			// ShaderClass sets the alpha test to 0x60 for the tree pass, where alpha comes straight
			// off the texture.  Here it is that alpha scaled down to the shadow's own opacity, so
			// every pixel in the crown would fail the same test and the shadow would be nothing at
			// all.  Test near zero instead: what is being rejected is the gaps between leaves.
			//
			DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAREF, TREE_SHADOW_ALPHAREF);
			DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
			DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_COLORARG1, D3DTA_TFACTOR);
			DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ALPHAOP, D3DTOP_MODULATE);
			DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ALPHAARG1, D3DTA_TEXTURE);
			DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_ALPHAARG2, D3DTA_TFACTOR);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
			DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_ALPHAOP, D3DTOP_DISABLE);
		}
		if (sunPass) {
			for (const ShadowRange &range : m_shadowRanges[bNdx])
				DX8Wrapper::Draw_Triangles(range.first, range.count/3, 0, m_curNumTreeVertices[bNdx]);
		} else {
			DX8Wrapper::Draw_Triangles(0, m_curNumTreeIndices[bNdx]/3, 0, m_curNumTreeVertices[bNdx]);
		}
	}
	if (shadowPass) {
		DX8Wrapper::Invalidate_Cached_Render_States();
	}
}

DECLARE_PERF_TIMER(Tree_Render)

//=============================================================================
// W3DTreeBuffer::drawTrees
//=============================================================================
/** Draws the trees.  Uses camera to cull. */
//=============================================================================
//-------------------------------------------------------------------------------------------------
/** Update pushed aside and toppling trees, once a logic frame like the sway: the push and sink
	counts are logic frames, and the topple's speeds were converted to them.  Run every render pass,
	they went as much faster as the picture rate was over the logic's.  Called at the render's sync
	point rather than from drawTrees: a toppling tree asks the partition whether the drawn player sees
	its cell, and its bounce plays an effect (LOGIC-THREAD.md phase 3). */
//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::stepTrees( void )
{
	if (!m_alwaysVisible && m_fractalTrees != TheGlobalData->m_fractalTrees) {
		retypeTrees();	// before the pause below: the options menu pauses the game.  The skirt's are placed again instead
	}
	Bool pause = TheScriptEngine->isTimeFrozenScript() || TheScriptEngine->isTimeFrozenDebug();
	if (TheGameLogic && TheGameLogic->isGamePaused()) {
		pause = true;
	}
	m_breezeForDraw = weatherBreezeInfo();
	m_pauseForDraw = pause;
	const UnsignedInt now = TheGameClient ? TheGameClient->getFrame() : 0;
	if (pause || now == m_lastTreeStepFrame) {
		return;
	}
	m_lastTreeStepFrame = now;
	// a fire counts logic frames, so it burns as long when a replay seek draws one frame in thirty
	const UnsignedInt logicNow = TheGameLogic ? TheGameLogic->getFrame() : now;
	const Bool isGusty = TheGlobalData->m_useTreeSway && TreeGust_isBlowing(logicNow);

	for (Int curTree=0; curTree<m_numTrees; curTree++) {
		const Bool charred = m_trees[curTree].burnTotal > 0 && stepBurningTree(curTree, logicNow);
		Int type = m_trees[curTree].treeType;
		if (type<0) { // deleted.
			continue;
		}
		// A tree whose vertices move this logic frame is marked, and only such a tree: one lying still
		// on the ground, or held up in the fog, rewrites nothing.  A burning one is written again as it chars.
		Bool moved = false;
		if(m_trees[curTree].m_toppleState == TOPPLE_FALLING ||
			 m_trees[curTree].m_toppleState == TOPPLE_FOGGED) {
			const W3DToppleState before = m_trees[curTree].m_toppleState;
			updateTopplingTree(m_trees+curTree);
			moved = before != TOPPLE_FOGGED || m_trees[curTree].m_toppleState != TOPPLE_FOGGED;
		} else if(m_trees[curTree].m_toppleState == TOPPLE_DOWN) {
			if (m_treeTypes[type].m_data->m_killWhenToppled) {
				moved = true;
				if (m_trees[curTree].m_sinkFramesLeft==0) {
					// delete it. [7/11/2003]  updateVertexBuffer takes it out of the picture: a fill of every
					// tree on the map for each one that sank cost a crowded battle over a millisecond a picture.
					m_trees[curTree].treeType = DELETED_TREE_TYPE;
				}
				m_trees[curTree].m_sinkFramesLeft--;
				m_trees[curTree].location.Z -= m_treeTypes[type].m_data->m_sinkDistance/m_treeTypes[type].m_data->m_sinkFrames;
				m_trees[curTree].m_mtx.Set_Translation(m_trees[curTree].location);
			}
		} else if (m_trees[curTree].pushAsideDelta!=0.0f) {
			moved = true;
			m_trees[curTree].pushAside += m_trees[curTree].pushAsideDelta;
			if (m_trees[curTree].pushAside>=1.0f) {
				m_trees[curTree].pushAsideDelta = -1.0/(Real)m_treeTypes[type].m_data->m_framesToMoveInward;
			} else if (m_trees[curTree].pushAside<=0.0f) {
				m_trees[curTree].pushAsideDelta = 0.0f;
				m_trees[curTree].pushAside = 0.0f;
			}
		}
		if (isGusty) {
			const Coord2D lean = TreeGust_leanOf(m_trees[curTree].location.X, m_trees[curTree].location.Y, logicNow);
			m_trees[curTree].airSway.blow(lean.x, lean.y);
		}
		const Bool swayed = m_trees[curTree].m_toppleState == TOPPLE_UPRIGHT
			&& m_trees[curTree].airSway.step(SECONDS_PER_LOGICFRAME_REAL);
		if (moved || charred || swayed) {
			if (!m_trees[curTree].moved) {
				m_trees[curTree].moved = true;
				m_movedTrees.push_back(curTree);
			}
			m_anyPushChanged = true;
			// a darker shade leaves its shape, and with it the sun map's cull, as it was, and a sway its height
			m_movedSinceCull = m_movedSinceCull || moved;
		}
	}
}

void W3DTreeBuffer::drawTrees(CameraClass * camera, RefRenderObjListIterator *pDynamicLightsIterator,
	const CameraClass *sunCamera)
{
	// While the sun's map holds the frame the trees are in it as their own shape, so the silhouettes,
	// the blob decals and the palms' flattened copies would shadow the ground a second time.
	const Bool mapped = SunShadow::OwnsSceneShadows(DX8Wrapper::_Get_D3D_Device());
	SunShadow::ReceiverExclusion sunReceivers(DX8Wrapper::_Get_D3D_Device(), !mapped);
	USE_PERF_TIMER(Tree_Render)
	if (!m_isTerrainPass && !sunCamera) {
		return;
	}

	// if breeze changes, always process the full update, even if not visible, 
	// so that things offscreen won't 'pop' when first viewed
	const BreezeInfo& info = m_breezeForDraw;
	Bool pause = m_pauseForDraw;
	Int i;
	if (!pause) {
		if (info.m_breezeVersion != m_curSwayVersion) 
		{
			updateSway(info);
		}		
	}

	//
	// m_curSwayStep is a per-LOGIC-frame increment, but drawTrees runs once per RENDER frame, so
	// with rendering uncapped the trees swayed at (fps/30)x speed. Advance the phase only when
	// the logic frame changed; the interpolation below still runs every render frame.
	//
	UnsignedInt swayNow = TheGameClient ? TheGameClient->getFrame() : 0;
	Bool stepSway = !pause && (swayNow != m_lastSwayFrame);
	if (stepSway) {
		m_lastSwayFrame = swayNow;
	}

	Vector3 swayFactor[MAX_SWAY_TYPES];
	for (i=0; i<MAX_SWAY_TYPES; i++) {
		if (stepSway) {
			m_curSwayOffset[i] += m_curSwayStep[i];
			if (m_curSwayOffset[i] > NUM_SWAY_ENTRIES-1) {
				m_curSwayOffset[i] -= NUM_SWAY_ENTRIES-1;
			}
		}
		Int minOffset = REAL_TO_INT_FLOOR(m_curSwayOffset[i]);
		if (minOffset>=0 && minOffset+1<NUM_SWAY_ENTRIES) {
			Real f2 = m_curSwayOffset[i] - minOffset;
			Real f1 = 1.0f - f2;
			swayFactor[i] = f1*m_swayOffsets[minOffset] + f2*m_swayOffsets[minOffset+1];
			swayFactor[i] *= m_curSwayFactor[i];
		}
	}
	
	if (!sunCamera) m_isTerrainPass = false;

	if (m_needToUpdateTexture) {
		m_needToUpdateTexture = false;
		updateTexture();
	}
	if (m_treeTexture==NULL) {
		return;
	}
	// The visible flags and the buffers built from them are shared by every pass.  A water mirror
	// culling them against its own frustum left the screen drawing the mirror's trees until the
	// next cull, and with the mirror skipping frames the trees flickered between the two sets.  The
	// mirror draws what the screen culled, which is what stands near the water it lands on.
	// A tree that came or went since the last cull drops the sun pass's key, whichever pass sees the
	// change first.  A moved one only matters to a cull asked to redo the sort keys: a sinking tree's
	// key follows its height.
	// GroundFoliage, Enhanced Trees or Leaf Lighting switched: the baked colours go with a refill, and
	// only GroundFoliage changes the bounds
	if (!sunCamera && (m_varietyBaked != W3DGrassBuffer::wanted() ||
			m_enhancedTreesBaked != (TheGlobalData->m_enhancedTrees && W3DGrassBuffer::available()) ||
			m_leavesBaked != (TheGlobalData->m_leafLightingMotion && W3DGrassBuffer::available()))) {
		m_anythingChanged = true;
	}
	if (m_anythingChanged || (m_movedSinceCull && m_updateAllKeys)) {
		m_sunCullValid = FALSE;
	}
	if (sunCamera || (m_updateAllKeys && !ShaderClass::Is_Backface_Culling_Inverted())) {
		cull(camera, sunCamera);
	}

	Int curTree;

	// Shadows are wanted under either option: the loop used to be gated on m_useShadowDecals alone,
	// so with volume shadows picked trees were the one thing in the scene standing on nothing.
	Bool drawShadows = !sunCamera && !mapped && (!TheWaterRenderObj || !TheWaterRenderObj->isModernFullMirror()) && (TheGlobalData->m_useShadowDecals || TheGlobalData->m_useShadowVolumes);
	Bool silhouetteShadows = drawShadows && treeSilhouetteShadows(m_dwTreeVertexShader);

	// Draw tree shadows.
	// Trees are batched vertices with no render object of their own, so the one shared blob decal
	// is all they can have.
	if (m_shadow && TheW3DProjectedShadowManager && drawShadows && !silhouetteShadows) {
		for (curTree=0; curTree<m_numTrees; curTree++) {
			Int type = m_trees[curTree].treeType;
			if (type<0) { // deleted.
				continue;
			}
			//DoShadow is the tree type's own say, and 27 of the game's 128 tree types never name it at
			//all - the module data defaults it to false, so those stood on clean ground.  With
			//ShadowsForProps on, every tree gets the blob and the flag only decides it when that is off.
			if (!m_trees[curTree].visible ||
				(!m_treeTypes[type].m_doShadow && !TheGlobalData->m_shadowsForProps)) {
				continue;
			}
			Real factor = 1.0f;
			if (m_trees[curTree].m_toppleState == TOPPLE_FALLING ||
					m_trees[curTree].m_toppleState == TOPPLE_DOWN) {
				continue;
			}
			m_shadow->setSize(m_treeTypes[type].m_shadowSize, -m_treeTypes[type].m_shadowSize*factor);
			m_shadow->setPosition(m_trees[curTree].location.X, m_trees[curTree].location.Y, m_trees[curTree].location.Z);
			TheW3DProjectedShadowManager->queueDecal(m_shadow);
		}
		TheW3DProjectedShadowManager->flushDecals(m_shadow->getTexture(0), SHADOW_DECAL);
	}

	// the pushed aside and toppling trees moved in stepTrees, at the sync point

	// ShadowsForProps decides which trees get a range in the sun pass, so a change rebuilds them.
	if (m_lastShadowsForProps != TheGlobalData->m_shadowsForProps) {
		m_lastShadowsForProps = TheGlobalData->m_shadowsForProps;
		m_anythingChanged = true;
	}
	if (m_anythingChanged) {
		const UnsignedInt fillStart = Clock_Milliseconds();
		loadTreesInVertexAndIndexBuffers(pDynamicLightsIterator);
		m_anythingChanged = false;
		if (m_lightRefill) {
			// the day and night cycle steps the trees on its coarse steps only; this is what one costs
			m_lightRefill = false;
			DEBUG_LOG(("TREE LIGHT REFILL: %d trees in %d ms at frame %d\n", m_numTrees,
								 (Int)(Clock_Milliseconds() - fillStart), TheGameLogic ? TheGameLogic->getFrame() : 0));
		}
	} else if (m_anyPushChanged) {
		m_anyPushChanged = false;
		updateVertexBuffer();
	}

//#define DEBUG_TEXTURE 1
#ifdef DEBUG_TEXTURE // Draw the combined texture for debugging. jba. [4/21/2003]
	// Setup the vertex buffer, shader & texture.
	DX8Wrapper::Set_Shader(detailAlphaShader);
	DX8Wrapper::Set_Texture(0,m_treeTexture);
	DynamicIBAccessClass ib_access(BUFFER_TYPE_DYNAMIC_DX8, 6);
	//draw an infinite sky plane
	DynamicVBAccessClass vb_access(BUFFER_TYPE_DYNAMIC_DX8, DX8_FVF_XYZNDUV2, 4);
	{
		DynamicIBAccessClass::WriteLockClass ibLock(&ib_access);
		UnsignedShort *ndx = ibLock.Get_Index_Array();

		if (ndx) {
			ndx[0] = 0;
			ndx[1] = 1;
			ndx[2] = 2;
			ndx[3] = 1;
			ndx[4] = 3;
			ndx[5] = 2;
		}
		DynamicVBAccessClass::WriteLockClass lock(&vb_access);
		VertexFormatXYZNDUV2* verts=lock.Get_Formatted_Vertex_Array();
		if(verts)
		{
			Real width = 300;
			Real origin = 40;
			verts[0].x=origin;
			verts[0].y=origin;
			verts[0].z=15;
			verts[0].u1=0;
			verts[0].v1=0;
			verts[0].diffuse=0xffffffff;
	
			verts[1].x=origin+width;
			verts[1].y=origin;
			verts[1].z=15;
			verts[1].u1=1;
			verts[1].v1=0;
			verts[1].diffuse=0xffffffff;
	
			verts[2].x=origin;
			verts[2].y=origin+width;
			verts[2].z=15;
			verts[2].u1=0;
			verts[2].v1=1;
			verts[2].diffuse=0xffffffff;
	
			verts[3].x=origin+width;
			verts[3].y=origin+width;
			verts[3].z=15;
			verts[3].u1=1;
			verts[3].v1=1;
			verts[3].diffuse=0xffffffff;
		}
	}

	DX8Wrapper::Set_Index_Buffer(ib_access,0);
	DX8Wrapper::Set_Vertex_Buffer(vb_access);

	Matrix3D tm(1);
	DX8Wrapper::Set_Transform(D3DTS_WORLD,tm);

	DX8Wrapper::Draw_Triangles(	0,2, 0,	4);	//draw a quad, 2 triangles, 4 verts
#endif


	Real stretchX, stretchY;
	Bool haveSun = treeShadowStretch(stretchX, stretchY);

	//
	// The trees the map placed as objects are not in this buffer, so they are drawn whether it has
	// anything in it or not - a map can have them with no batched tree in sight at all.  This sits
	// on both sides of the early return rather than before it, and after the tree pass rather than
	// before, so that nothing it leaves on the device can reach the trees: it is its own pass and
	// it ends with Invalidate_Cached_Render_States.
	//
	if (m_curNumTreeIndices[0] == 0) {
		if (drawShadows && haveSun) {
			drawModelShadows(camera, stretchX, stretchY);
		}
		return;
	}

	D3DXMATRIX mat;
	if (m_dwTreeVertexShader) {
		//
		// This has to be applied first, and the trees disappear off the side of the world without it.
		// _Get_DX8_Transform below asks the device for the matrix, while DX8Wrapper::Set_Transform -
		// which is how the caller handed us the terrain's world matrix - only marks its own copy
		// dirty and sends nothing.  Read before the pending state is flushed and what comes back is
		// whatever the last thing drawn happened to leave on the device, which is a different wrong
		// matrix depending on where the camera is standing.  EA read these after two applies for
		// exactly this reason; this is that, made deliberate.
		//
		DX8Wrapper::Apply_Render_State_Changes();
		D3DXMATRIX matProj, matView, matWorld;
		DX8Wrapper::_Get_DX8_Transform(D3DTS_WORLD, *(Matrix4x4*)&matWorld);
		DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, *(Matrix4x4*)&matView);
		DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, *(Matrix4x4*)&matProj);
		D3DXMatrixMultiply( &mat, &matView, &matProj );
		D3DXMatrixMultiply( &mat, &matWorld, &mat );
	}

	//
	// The tree's own shadow, cast by the tree's own triangles.
	//
	// Trees.nvv already computes h = vertex Z minus the tree's base Z (the base rides in the normal
	// slot as v1.z) and then writes position = h * c[8+swayType] + vertex.  That is a shear about
	// the base, which is exactly what a shadow projected onto a flat ground plane is.  Hand it
	// (sunX, sunY, -1, 0) instead of the breeze and the same instruction lays the tree down: xy
	// slides along the ground by the sun's angle, and z collapses to the base height.  No second
	// shader, which matters here - the .vso files come out of the shipped big files and this fork
	// has no assembler to build a new one.
	//
	// The shape is the tree's own texture alpha, so leaf gaps are holes in the shadow, and the
	// breeze is added on top of the sun so the shadow sways with the tree that casts it.  Toppling
	// and push-aside are already baked into the vertices, so a falling tree's shadow falls with it.
	//
	// What this does not do is follow the terrain: the shadow is flat at the tree's own base
	// height, so on a slope part of it sinks under the ground and is clipped by the depth test.
	//
	if (silhouetteShadows && haveSun) {
		// v * translate(0,0,lift) * worldViewProj, by hand: with row vectors the product's
		// translation row is the lift times row 3, added to row 4.
		D3DXMATRIX shadowMat = mat;
		shadowMat._41 += TREE_SHADOW_LIFT * shadowMat._31;
		shadowMat._42 += TREE_SHADOW_LIFT * shadowMat._32;
		shadowMat._43 += TREE_SHADOW_LIFT * shadowMat._33;
		shadowMat._44 += TREE_SHADOW_LIFT * shadowMat._34;
		D3DXMatrixTranspose( &shadowMat, &shadowMat );
		DX8Wrapper::Set_Vertex_Shader_Constant(  4, &shadowMat,  4 );

		// c8 is the entry a tree with no sway reads, c9 and up are the sway types.
		Vector4 flat(stretchX, stretchY, -1.0f, m_leavesBaked ? -1.f : 0.f);
		DX8Wrapper::Set_Vertex_Shader_Constant(  8, &flat,  1 );
		for	(i=0; i<MAX_SWAY_TYPES; i++) {
			Vector4 flatSway(stretchX + swayFactor[i].X, stretchY + swayFactor[i].Y, -1.0f, 0);
			DX8Wrapper::Set_Vertex_Shader_Constant(  9+i, &flatSway,  1 );
		}

		DX8Wrapper::Set_Shader(treeShadowShader);
		DX8Wrapper::Set_Texture(0,m_treeTexture);
		DX8Wrapper::Set_Texture(1,NULL);
		DX8Wrapper::Set_Vertex_Shader(m_dwTreeVertexShader);
		DX8Wrapper::Apply_Render_State_Changes();
		drawTreeBuffers(true);
	}

	DX8Wrapper::Set_Shader(detailAlphaShader);

	DX8Wrapper::Set_Texture(0,m_treeTexture);
	DX8Wrapper::Set_Texture(1,NULL);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0,  D3DTSS_TEXCOORDINDEX, 0);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1,  D3DTSS_TEXCOORDINDEX, 1);
	// Draw all the trees.
	DX8Wrapper::Apply_Render_State_Changes();
	if (!sunCamera) W3DShaderManager::setShroudTex(1);
	DX8Wrapper::Apply_Render_State_Changes();
 
	if (m_dwTreeVertexShader) {
		D3DXMatrixTranspose( &mat, &mat );

		// c4  - Composite World-View-Projection Matrix
		DX8Wrapper::Set_Vertex_Shader_Constant(  4, &mat,  4 );

		//
		// The matrix the trees are about to be drawn with, checked against the one the device is
		// actually holding at this moment.  This is not a debugging leftover: reading a transform
		// out of the device before the wrapper has flushed its pending state hands back whatever
		// the last thing drawn left there, the trees go off the side of the world, and nothing about
		// the tree buffer looks wrong while it happens - the vertices are all present and the draw
		// call is made.  Two GetTransforms a frame is a cheap price for never hunting that again.
		//
		{
			D3DXMATRIX nowWorld, nowView, nowProj, nowWvp;
			DX8Wrapper::_Get_DX8_Transform(D3DTS_WORLD, *(Matrix4x4*)&nowWorld);
			DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, *(Matrix4x4*)&nowView);
			DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, *(Matrix4x4*)&nowProj);
			D3DXMatrixMultiply( &nowWvp, &nowView, &nowProj );
			D3DXMatrixMultiply( &nowWvp, &nowWorld, &nowWvp );
			D3DXMatrixTranspose( &nowWvp, &nowWvp );
			Real worst = 0.0f;
			const Real *a = (const Real *)&mat;
			const Real *b = (const Real *)&nowWvp;
			for (Int e=0; e<16; e++) {
				Real d = a[e] - b[e];
				if (d < 0.0f) d = -d;
				if (d > worst) worst = d;
			}
			if (worst > 0.001f) {
				DEBUG_LOG(("TREEMATRIX the trees are being drawn with the wrong matrix, worst term off by %f\n",
					worst));
			}
		}
		// c8.w flags edge coverage (1) and leaves (2). Negative means
		// restore packed opacity in the shadow pass without the fine motion.
		const float flags = (m_enhancedTreesBaked && !sunCamera ? 1.f : 0.f)
			+ (m_leavesBaked ? (sunCamera ? -1.f : 2.f) : 0.f);
		Vector4 noSway(0,0,0,flags);
		DX8Wrapper::Set_Vertex_Shader_Constant(  8, &noSway,  1 );
		if (m_leavesBaked && !sunCamera) {
			const Vector3 sight = -camera->Get_Transform().Get_Z_Vector();
			const Coord3D &ray = TheGlobalData->m_terrainLightPos[0];
			const RGBColor &sun = TheGlobalData->m_terrainDiffuse[0];
			const float light = FoliagePlacement::Leaves::sunlight(sight.X,sight.Y,ray.x,ray.y,
				(sun.red+sun.green+sun.blue)*.66f);
			const float seconds = TheGameLogic ? (float)TheGameLogic->getFrame()/LOGICFRAMES_PER_SECOND : 0;
			Vector4 leaf(seconds,light,TheGlobalData->m_useTreeSway ? 1.f : 0.f,0);
			DX8Wrapper::Set_Vertex_Shader_Constant(21,&leaf,1);
		}

		// c8 - c8+MAX_SWAY_TYPES - the sway amount.
		for	(i=0; i<MAX_SWAY_TYPES; i++) {
			Vector4 sway4(swayFactor[i].X, swayFactor[i].Y, swayFactor[i].Z, 0);
			DX8Wrapper::Set_Vertex_Shader_Constant(  9+i, &sway4,  1 );
		}

		W3DShroud *shroud;
		if ((shroud=TheTerrainRenderObject->getShroud()) != 0) {
			// Setup shroud texture info [6/6/2003]
			float xoffset = 0;
			float yoffset = 0;
			Real width=shroud->getCellWidth();
			Real height=shroud->getCellHeight();

			xoffset = -(float)shroud->getDrawOriginX() + width;
			yoffset = -(float)shroud->getDrawOriginY() + height;
			Vector4 offset(xoffset, yoffset, 0, 0);
			DX8Wrapper::Set_Vertex_Shader_Constant(  32, &offset,  1 );
			width = 1.0f/(width*shroud->getTextureWidth());
			height = 1.0f/(height*shroud->getTextureHeight());
			offset.Set(width, height, 1, 1);
			DX8Wrapper::Set_Vertex_Shader_Constant(  33, &offset,  1 );

		} else {
			Vector4 offset(0,0,0,0);
			DX8Wrapper::Set_Vertex_Shader_Constant(  32, &offset,  1 );
			DX8Wrapper::Set_Vertex_Shader_Constant(  33, &offset,  1 );
		}

		DX8Wrapper::Set_Vertex_Shader(m_dwTreeVertexShader);
#if 0
		DX8Wrapper::Set_Pixel_Shader(m_dwTreePixelShader);
		// a.c. 6/16 - allow switching between normal and 2X mode for terrain
		Real mulTwoX = 0.5f;
		if(TheGlobalData && TheGlobalData->m_useOverbright)
			mulTwoX = 1.0f;	
		DX8Wrapper::_Get_D3D_Device()->SetPixelShaderConstant(1, D3DXVECTOR4(mulTwoX, mulTwoX, mulTwoX, mulTwoX), 1);
#endif

	} else {
		DX8Wrapper::Set_Vertex_Format(DX8_FVF_XYZNDUV1);
	}


	if (sunCamera) {
		// Leaves are thin cards. Capture both faces with the same alpha cutoff as
		// the visible tree, and never stamp the shroud into their shadow shape.
		DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHABLENDENABLE, FALSE);
		DX8Wrapper::Set_DX8_Render_State(D3DRS_CULLMODE, D3DCULL_NONE);
	}
	drawTreeBuffers(false, sunCamera != NULL);

	DX8Wrapper::Set_Vertex_Format(DX8_FVF_XYZNDUV1);
	DX8Wrapper::Set_Pixel_Shader(NULL);
	DX8Wrapper::Invalidate_Cached_Render_States();	//code above mucks around with W3D states so make sure we reset

	//the object trees' shadows, last, after the trees themselves have been drawn and the states reset
	if (drawShadows && haveSun) {
		drawModelShadows(camera, stretchX, stretchY);
	}
}

//-------------------------------------------------------------------------------------------------
///< Start the toppling process by giving a force vector
//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::applyTopplingForce( TTree *tree, const Coord3D* toppleDirection, Real toppleSpeed,
																			 UnsignedInt options )
{
	if (tree->m_toppleState != TOPPLE_UPRIGHT) {
		return;
	}
	const W3DTreeDrawModuleData* d = m_treeTypes[tree->treeType].m_data;
  // Having a low toppleSpeed is BAD. In particular, if the toppleSpeed is exactly 0, the
  // tree will stay upright forever, frozen in place (because the sway update is dead) 
  // but never dying
  // MinimumToppleSpeed is per retail frame and the tree steps once a logic frame
  const Real minimumToppleSpeed = ConvertRetailPerFrameRate( d->m_minimumToppleSpeed );
  if ( toppleSpeed < minimumToppleSpeed )
  {
    toppleSpeed = minimumToppleSpeed;
  }

	tree->m_toppleDirection = *toppleDirection;
	tree->m_toppleDirection.normalize();
	tree->m_angularAccumulation = 0;

	// toppleSpeed is per logic frame; the acceleration taken from it is per frame squared, so it
	// halves once more, as in ToppleUpdate
	tree->m_angularVelocity = toppleSpeed * d->m_initialVelocityPercent;
	tree->m_angularAcceleration = ConvertRetailPerFrameRate( toppleSpeed * d->m_initialAccelPercent );
	tree->m_toppleState = TOPPLE_FALLING;
	tree->m_options = options;
	Coord3D pos;
	pos.set(tree->location.X, tree->location.Y, tree->location.Z);
	FXList::doFXPos(d->m_toppleFX, &pos);
	m_anyPushChanged = true;
	tree->m_mtx.Make_Identity();
	tree->m_mtx.Set_Translation(tree->location);

}

// A burning tree, every number spread by the tree's own hash so no two burn alike.  It catches with a
// small flame, the crown goes up a moment later, smoke rises through all of it, it chars black, lights
// its neighbours, and either falls and sinks or is left standing as a black snag.  The fire runs a few
// trees deep from where it caught, so a forest burns along a front and not over the whole map.
static const Real TREE_BURN_SECONDS_LEAST = 6.5f;
static const Real TREE_BURN_SECONDS_SPREAD = 5.0f;
static const Real TREE_CROWN_AT_SHARE = 0.12f;			///< of the burn gone, the crown is alight (spread by up to as much again)
static const Real TREE_CROWN_OUT_AT_SHARE = 0.72f;	///< of the burn gone, the crown is out and the small flames are left
static const Real TREE_EMBERS_OUT_AT_SHARE = 0.9f;
static const Real TREE_SPREAD_AT_SHARE = 0.25f;		///< the earliest it lights its neighbours, spread by up to 0.25 more
static const Real TREE_FALL_AT_SHARE = 0.45f;			///< the earliest it falls, spread by up to 0.35 more
static const UnsignedInt TREE_STANDS_CHANCE = 80;	///< of 255: left standing as a snag
static const Real TREE_CHAR_MOST = 0.86f;				///< of its shade taken off when burnt through
static const Real TREE_CHAR_BY_SHARE = 0.65f;			///< of the burn gone, it is as black as it gets
static const Real TREE_SPREAD_REACH = 34.0f;
static const Int TREE_SPREAD_GENERATIONS = 4;
static const UnsignedInt TREE_SPREAD_CHANCE = 150;	///< of 255 for each neighbour, by a hash of the pair
static const char *const TREE_CROWN_FIRE = "FireTreeSmall";
static const char *const TREE_SMALL_FIRE = "FireTreeSmaller";
static const char *const TREE_SMOKE = "SmokeTreeSmall";
// A blast's push at its middle, as a share of the tree type's own minimum fall speed on top of it:
// the nearest trees fall three times as fast as those at the edge.
static const Real TREE_BLAST_EXTRA_SPEED = 2.0f;
static const Int MAX_BURNING_TREES = 80;		///< three particle systems each; past it a fire stops spreading
static const Int TREE_CHAR_STEPS = 16;			///< a burning tree's vertices are written again 16 times, not every frame

static UnsignedInt treeFireHash(UnsignedInt a, UnsignedInt b)
{
	UnsignedInt h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	return h;
}

/// A tree's own share from 0 to 1 for one purpose: salt picks which.
static Real treeFireUnit(Int index, UnsignedInt salt)
{
	return (Real)(treeFireHash((UnsignedInt)index, salt) & 0xFFFF) / 65535.0f;
}

//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::blastTrees(const Vector3 &at, Real radius)
{
	for (Int i = 0; i < m_numTrees; i++) {
		TTree &tree = m_trees[i];
		if (tree.treeType < 0 || tree.m_toppleState != TOPPLE_UPRIGHT || tree.drawableID == INVALID_DRAWABLE_ID
				|| !m_treeTypes[tree.treeType].m_data->m_doTopple) {
			continue;
		}
		Coord3D away;
		away.set(tree.location.X - at.X, tree.location.Y - at.Y, 0.0f);
		const Real dist = away.length();
		if (dist >= radius) {
			continue;
		}
		if (dist < 0.5f) {
			away.set(1.0f, 0.0f, 0.0f);	// right under it: any way will do
		}
		const Real minimum = ConvertRetailPerFrameRate(m_treeTypes[tree.treeType].m_data->m_minimumToppleSpeed);
		applyTopplingForce(&tree, &away, minimum * (1.0f + TREE_BLAST_EXTRA_SPEED * (1.0f - dist / radius)), W3D_TOPPLE_OPTIONS_NONE);
	}
}

//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::lightTree(TTree &tree, UnsignedInt *system, const char *templateName, const Coord3D &where, Real size)
{
	const ParticleSystemTemplate *look = TheParticleSystemManager ? TheParticleSystemManager->findTemplate(templateName) : NULL;
	ParticleSystem *made = look ? TheParticleSystemManager->createParticleSystem(look) : NULL;
	if (made == NULL) {
		return;
	}
	// the burn is never saved, so a loaded save or a replay seek must not bring its flames back
	made->setSaveable(FALSE);
	made->setPosition(&where);
	made->setSizeMultiplier(size);
	*system = made->getSystemID();
}

//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::igniteTree(Int index, Int generation)
{
	TTree &tree = m_trees[index];
	if (tree.treeType < 0 || tree.burnt || tree.drawableID == INVALID_DRAWABLE_ID || m_burningTrees >= MAX_BURNING_TREES) {
		return;
	}
	++m_burningTrees;
	tree.burnt = true;
	tree.burnStart = TheGameLogic ? TheGameLogic->getFrame() : 0;
	tree.burnAge = 0;
	tree.burnTotal = REAL_TO_UNSIGNEDINT((TREE_BURN_SECONDS_LEAST + TREE_BURN_SECONDS_SPREAD * treeFireUnit(index, 1)) * LOGICFRAMES_PER_SECOND);
	tree.burnGeneration = generation;
	tree.fireSeen = false;	// stepBurningTree lights it, where the player sees it
}

//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::igniteTrees(const Vector3 &at, Real radius, Int generation)
{
	for (Int i = 0; i < m_numTrees; i++) {
		const TTree &tree = m_trees[i];
		const Real dx = tree.location.X - at.X;
		const Real dy = tree.location.Y - at.Y;
		// the flame reaches the crown as well as the trunk
		const Real reach = radius + 0.5f * tree.bounds.Radius;
		if (dx * dx + dy * dy < reach * reach) {
			igniteTree(i, generation);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::putOutFires(void)
{
	if (m_burningTrees == 0) {
		return;	// also what keeps the constructor's call off the uninitialised trees
	}
	for (Int i = 0; i < m_numTrees; i++) {
		TTree &tree = m_trees[i];
		UnsignedInt *systems[] = { &tree.fireSystem, &tree.emberSystem, &tree.smokeSystem };
		for (UnsignedInt *system : systems) {
			if (*system != INVALID_PARTICLE_SYSTEM_ID && TheParticleSystemManager) {
				TheParticleSystemManager->destroyParticleSystemByID((ParticleSystemID)*system);
			}
			*system = INVALID_PARTICLE_SYSTEM_ID;
		}
		tree.burnTotal = 0;
	}
	m_burningTrees = 0;
}

//-------------------------------------------------------------------------------------------------
/** A burning tree, brought up to the logic frame now.  Each moment of its burn is taken when its age
	* passes it, so a replay seek that steps one drawn frame in thirty misses none.  Its flames and smoke
	* follow the crown as it falls, and they all go out when it has burnt through or sunk.  In the fog it
	* burns on unseen, with no flames and its shade as it was; one that burnt through there waits, black,
	* for the player to see it.  TRUE when its char deepened a step. */
//-------------------------------------------------------------------------------------------------
Bool W3DTreeBuffer::stepBurningTree(Int index, UnsignedInt now)
{
	TTree &tree = m_trees[index];
	const UnsignedInt before = tree.burnAge;
	const UnsignedInt age = now - tree.burnStart;
	tree.burnAge = age;
	const auto passes = [before, age](UnsignedInt moment) { return before < moment && age >= moment; };
	const Real total = (Real)tree.burnTotal;
	const UnsignedInt crownAt = REAL_TO_UNSIGNEDINT(total * TREE_CROWN_AT_SHARE * (1.0f + treeFireUnit(index, 4)));
	const UnsignedInt crownOutAt = REAL_TO_UNSIGNEDINT(total * TREE_CROWN_OUT_AT_SHARE);
	const UnsignedInt embersOutAt = REAL_TO_UNSIGNEDINT(total * TREE_EMBERS_OUT_AT_SHARE);
	const UnsignedInt spreadAt = REAL_TO_UNSIGNEDINT(total * (TREE_SPREAD_AT_SHARE + 0.25f * treeFireUnit(index, 5)));
	const UnsignedInt fallAt = REAL_TO_UNSIGNEDINT(total * (TREE_FALL_AT_SHARE + 0.35f * treeFireUnit(index, 6)));
	const Bool stands = (treeFireHash(index, 7) & 0xFF) < TREE_STANDS_CHANCE || !m_treeTypes[max(tree.treeType, 0)].m_data->m_doTopple;
	const Bool gone = tree.treeType < 0;
	const Bool seen = !gone && BaseHeightMapRenderObjClass::isInSight(tree.location.X, tree.location.Y);
	const Bool cameIntoSight = seen && !tree.fireSeen;
	tree.fireSeen = seen;

	// where the crown is now: standing, or carried down with the tree as it falls
	Vector3 crownLocal(0.0f, 0.0f, tree.bounds.Center.Z - tree.location.Z);
	Vector3 crown = tree.bounds.Center;
	if (tree.m_toppleState != TOPPLE_UPRIGHT) {
		tree.m_mtx.Transform_Vector(tree.m_mtx, crownLocal, &crown);
	}
	const Coord3D crownAt3 = { crown.X, crown.Y, crown.Z };

	if (cameIntoSight && age < embersOutAt) {
		// it catches low on one side of the trunk, never in the crown's middle
		const Real side = 2.0f * PI * treeFireUnit(index, 2);
		const Real out = 0.3f * tree.bounds.Radius;
		const Coord3D low = { tree.location.X + out * WWMath::Cos(side), tree.location.Y + out * WWMath::Sin(side),
			tree.location.Z + 0.3f * (tree.bounds.Center.Z - tree.location.Z) };
		lightTree(tree, &tree.emberSystem, TREE_SMALL_FIRE, low, 0.6f + 0.5f * treeFireUnit(index, 3));
	}
	if (seen && (passes(crownAt) || (cameIntoSight && age >= crownAt)) && age < crownOutAt) {
		lightTree(tree, &tree.fireSystem, TREE_CROWN_FIRE, crownAt3, 0.55f + 0.6f * treeFireUnit(index, 8));
		const Coord3D top = { crown.X, crown.Y, crown.Z + 0.6f * crownLocal.Z };
		lightTree(tree, &tree.smokeSystem, TREE_SMOKE, top, 0.7f + 0.6f * treeFireUnit(index, 9));
	}
	if (!gone && passes(spreadAt) && tree.burnGeneration < TREE_SPREAD_GENERATIONS) {
		// ponytail: a scan of every tree for each one that spreads, fine for a map's few thousand; walk
		// m_areaPartition if a napalm strike over a big forest ever shows in the frame time
		for (Int j = 0; j < m_numTrees; j++) {
			if (j == index || m_trees[j].treeType < 0 || (treeFireHash(index, j) & 0xFF) >= TREE_SPREAD_CHANCE) {
				continue;
			}
			const Real dx = m_trees[j].location.X - tree.location.X;
			const Real dy = m_trees[j].location.Y - tree.location.Y;
			if (dx * dx + dy * dy < TREE_SPREAD_REACH * TREE_SPREAD_REACH) {
				igniteTree(j, tree.burnGeneration + 1);
			}
		}
	}
	if (!gone && !stands && passes(fallAt) && tree.m_toppleState == TOPPLE_UPRIGHT) {
		const Real angle = 2.0f * PI * treeFireUnit(index, 10);
		Coord3D way;
		way.set(WWMath::Cos(angle), WWMath::Sin(angle), 0.0f);
		applyTopplingForce(&tree, &way, 0.0f, W3D_TOPPLE_OPTIONS_NONE);
	}

	UnsignedInt *systems[] = { &tree.fireSystem, &tree.emberSystem, &tree.smokeSystem };
	const Bool outNow[] = { !seen || age >= crownOutAt, !seen || age >= embersOutAt, !seen || age >= tree.burnTotal };
	for (Int s = 0; s < 3; ++s) {
		if (*systems[s] == INVALID_PARTICLE_SYSTEM_ID) {
			continue;
		}
		ParticleSystem *system = TheParticleSystemManager->findParticleSystem((ParticleSystemID)*systems[s]);
		if (system == NULL || outNow[s]) {
			if (system) {
				system->destroy();
			}
			*systems[s] = INVALID_PARTICLE_SYSTEM_ID;
		} else if (tree.m_toppleState != TOPPLE_UPRIGHT && s != 1) {
			system->setPosition(&crownAt3);
		}
	}
	const Real wasCharred = tree.charring;
	const Real share = min(1.0f, (Real)age / (TREE_CHAR_BY_SHARE * total));
	if (seen) {
		tree.charring = TREE_CHAR_MOST * floorf(share * TREE_CHAR_STEPS) / TREE_CHAR_STEPS;
	}
	if ((gone || age >= tree.burnTotal) && before < tree.burnTotal) {
		--m_burningTrees;
	}
	if (gone || (seen && age >= tree.burnTotal)) {
		tree.burnTotal = 0;
	}
	return !gone && tree.charring != wasCharred;
}

// this is our "bounce" limit -- slightly less that 90 degrees, to account for slop.
static const Real ANGULAR_LIMIT = PI/2 - PI/64;

//-------------------------------------------------------------------------------------------------
///< Keep track of rotational fall distance, bounce and/or stop when needed.
//-------------------------------------------------------------------------------------------------
void W3DTreeBuffer::updateTopplingTree(TTree *tree)
{
	//DLOG(Debug::Format("updating W3DTreeBuffer %08lx\n",this));
	DEBUG_ASSERTCRASH(tree->m_toppleState != TOPPLE_UPRIGHT, ("hmm, we should be sleeping here"));
	if ( (tree->m_toppleState == TOPPLE_UPRIGHT)  ||  (tree->m_toppleState == TOPPLE_DOWN) )
		return;

	const W3DTreeDrawModuleData* d = m_treeTypes[tree->treeType].m_data;
	Int localPlayerIndex = ThePlayerList ? TheObserverCamera.getShroudPlayerIndex() : 0;
	Coord3D pos;
	pos.set(tree->location.X, tree->location.Y, tree->location.Z);
	ObjectShroudStatus ss = ThePartitionManager->getPropShroudStatusForPlayer(localPlayerIndex, &pos);
	if (ss==OBJECTSHROUD_FOGGED) {
		// Don't update fogged trees. [8/11/2003]
		tree->m_toppleState = TOPPLE_FOGGED;
		return;
	} else if (tree->m_toppleState == TOPPLE_FOGGED) {
		// was fogged, now isn't.  
		tree->m_angularVelocity = 0;
		tree->m_toppleState = TOPPLE_DOWN;
		tree->m_mtx.In_Place_Pre_Rotate_X(-ANGULAR_LIMIT * tree->m_toppleDirection.y);
		tree->m_mtx.In_Place_Pre_Rotate_Y(ANGULAR_LIMIT * tree->m_toppleDirection.x);
		if (d->m_killWhenToppled) {
			// If got killed in the fog, just remove. jba [8/11/2003]
			tree->m_sinkFramesLeft = 0;
		}
		return;
	}
	const Real VELOCITY_BOUNCE_LIMIT = ConvertRetailPerFrameRate(0.01f);				// if the velocity after a bounce will be this or lower, just stop at zero
	const Real VELOCITY_BOUNCE_SOUND_LIMIT = ConvertRetailPerFrameRate(0.03f);	// and if this low, then skip the bounce sound

	Real curVelToUse = tree->m_angularVelocity;
	if (tree->m_angularAccumulation + curVelToUse > ANGULAR_LIMIT)
		curVelToUse = ANGULAR_LIMIT - tree->m_angularAccumulation;

	tree->m_mtx.In_Place_Pre_Rotate_X(-curVelToUse * tree->m_toppleDirection.y);
	tree->m_mtx.In_Place_Pre_Rotate_Y(curVelToUse * tree->m_toppleDirection.x);

	
	tree->m_angularAccumulation += curVelToUse;
	if ((tree->m_angularAccumulation >= ANGULAR_LIMIT) && (tree->m_angularVelocity > 0))
	{
		// Hit so either bounce or stop if too little remaining velocity.
		tree->m_angularVelocity *= -d->m_bounceVelocityPercent;

		if( BitTest( tree->m_options, W3D_TOPPLE_OPTIONS_NO_BOUNCE ) == TRUE || 
				fabs(tree->m_angularVelocity) < VELOCITY_BOUNCE_LIMIT )
		{
			// too slow, just stop
			tree->m_angularVelocity = 0;
			tree->m_toppleState = TOPPLE_DOWN;
			if (d->m_killWhenToppled) {
				tree->m_sinkFramesLeft = d->m_sinkFrames;
			}
		}
		else if( fabs(tree->m_angularVelocity) >= VELOCITY_BOUNCE_SOUND_LIMIT )
		{
			// fast enough bounce to warrant the bounce fx
			if( BitTest( tree->m_options, W3D_TOPPLE_OPTIONS_NO_FX ) == FALSE ) {
				Vector3 loc(0, 0, 3*TREE_RADIUS_APPROX); // Kinda towards the top of the tree. jba. [7/11/2003]
				Vector3 xloc;
				tree->m_mtx.Transform_Vector(tree->m_mtx, loc, &xloc);
				Coord3D pos;
				pos.set(xloc.X, xloc.Y, xloc.Z);
				FXList::doFXPos(d->m_bounceFX, &pos);
			}
		}
	}
	else
	{
		tree->m_angularVelocity += tree->m_angularAcceleration;
	}

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DTreeBuffer::crc( Xfer *xfer )
{
	// empty. jba [8/11/2003]	
}  // end CRC

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void W3DTreeBuffer::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	Int i;
	Int numTrees = m_numTrees;
	xfer->xferInt(&numTrees);
	if (xfer->getXferMode() == XFER_LOAD)	{	
		putOutFires();
		m_numTrees = 0;
		m_grownVertices = 0;	// the map's own trees were counted when it loaded, and all come again
		m_grownIndices = 0;
		for (i=0; i<PARTITION_WIDTH_HEIGHT*PARTITION_WIDTH_HEIGHT; i++) {
			m_areaPartition[i] = END_OF_PARTITION;
		}
	}

	// Save trees. [8/11/2003]
	for	(i=0; i<numTrees; i++) {
		TTree tree;
		memset(&tree, 0, sizeof(tree));
		AsciiString modelName;
		AsciiString modelTexture;
		Int treeType = DELETED_TREE_TYPE;
		if (xfer->getXferMode() != XFER_LOAD) {
			tree = m_trees[i];
			treeType = m_trees[i].treeType;
			if (treeType != DELETED_TREE_TYPE) {
				modelName = m_treeTypes[treeType].m_data->m_modelName;
				modelTexture = m_treeTypes[treeType].m_data->m_textureName;
			}
		}
		xfer->xferAsciiString(&modelName);
		xfer->xferAsciiString(&modelTexture);
		if (xfer->getXferMode() == XFER_LOAD) {
			Int j;
			for (j=0; j<m_numTreeTypes; j++) {
				if (m_treeTypes[j].m_data->m_modelName.compareNoCase(modelName)==0 && 
						m_treeTypes[j].m_data->m_textureName.compareNoCase(modelTexture)==0) {
					treeType = j;
					break;
				}
			}
		}
				
		xfer->xferReal(&tree.location.X);
		xfer->xferReal(&tree.location.Y);
		xfer->xferReal(&tree.location.Z);

		xfer->xferReal(&tree.scale);	///< Scale at location.
		xfer->xferReal(&tree.sin);	///< Sine of the rotation angle at location.
		xfer->xferReal(&tree.cos);	///< Cosine of the rotation angle at location.

		xfer->xferDrawableID(&tree.drawableID);	///< Drawable this tree corresponds to.

		// Topple parameters. [7/7/2003]
		xfer->xferReal(&tree.m_angularVelocity);	///< Velocity in degrees per frame (or is it radians per frame?)
		xfer->xferReal(&tree.m_angularAcceleration);	///< Acceleration angularVelocity is increasing
		xfer->xferCoord3D(&tree.m_toppleDirection);	///< Z-less direction we are toppling
		xfer->xferUser(&tree.m_toppleState, sizeof(tree.m_toppleState));	///< Stage this module is in.
		xfer->xferReal(&tree.m_angularAccumulation);	///< How much have I rotated so I know when to bounce.
		xfer->xferUnsignedInt(&tree.m_options);	///< topple options
		xfer->xferMatrix3D(&tree.m_mtx);
		xfer->xferUnsignedInt(&tree.m_sinkFramesLeft);	///< Toppled trees sink into the terrain & disappear, how many frames left.

		if (xfer->getXferMode() == XFER_LOAD && treeType != DELETED_TREE_TYPE && treeType < m_numTreeTypes) {
			Coord3D pos;
			pos.set(tree.location.X, tree.location.Y, tree.location.Z);
			Real angle = 0;
			addTree(tree.drawableID, pos, tree.scale, angle, 0, m_treeTypes[treeType].m_data);
			if (m_numTrees) {
				TTree *curTree = &m_trees[m_numTrees-1];
				curTree->m_angularAcceleration = tree.m_angularAcceleration;
				curTree->m_angularVelocity = tree.m_angularVelocity;
				curTree->m_toppleDirection = tree.m_toppleDirection;
				curTree->m_toppleState = tree.m_toppleState;
				curTree->m_options = tree.m_options;
				curTree->m_mtx = tree.m_mtx;
				curTree->m_sinkFramesLeft = tree.m_sinkFramesLeft;
			}
		}
	}

}  // end xfer

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DTreeBuffer::loadPostProcess( void )
{
	// empty. jba [8/11/2003]	
}  // end loadPostProcess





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

// TerrainTex.h
// Class to generate texture for terrain.
// Author: John Ahlquist, April 2001

#pragma once

#ifndef TERRAINTEX_H
#define TERRAINTEX_H

//#define DO_8STAGE_TERRAIN_PASS		//optimized terrain rendering for Nvidia based cards

#include <vector>
#include "WW3D2/texture.h"
#include "WWMath/matrix3d.h"
#include "Common/AsciiString.h"
#include "Lib/BaseType.h"

class WorldHeightMap;
#define TILE_OFFSET 8

/** The terrain shaders and the blend tiles set their own filters from GameData's BilinearTerrainTex
	and TrilinearTerrainTex after the texture applied the player's, so the ground stayed linear whatever
	Texture Filtering said: Bilinear, Trilinear and Anisotropic 16x drew one ground.  With it, 16x against
	Bilinear is 4.6 of 255 apart on far ground at a grazing view, 2.6 in the middle distance and nothing
	on magnified ground (Heartland Shield, 2026-12-18).  An NVIDIA driver forces its own anisotropy on an
	exe named generals.exe, so measure under another name or every entry reads alike.  Called after
	each of those blocks, this puts the player's anisotropic choice back on a stage left linear. */
void applyPlayerAnisotropyToTerrainStage( Int stage );
/** ***********************************************************************
**                             TerrainTextureClass
***************************************************************************/
class TerrainTextureClass : public TextureClass
{
	W3DMPO_GLUE(TerrainTextureClass)
protected:
	virtual void Apply(unsigned int stage);

public:
		/// Create texture for a height map.
		TerrainTextureClass(int height);

		/// Create texture for a height map.
		TerrainTextureClass(int height, int width);

		// just use default destructor. ~TerrainTextureClass(void);
public:
	int update(WorldHeightMap *htMap); ///< Sets the pixels, and returns the actual height of the texture.
	Bool updateFlat(WorldHeightMap *htMap, Int xCell, Int yCell, Int cellWidth, Int pixelsPerCell); ///< Sets the pixels.
	/// Lays each key's block of tiles at its origin (WorldHeightMap::getSkirtFlatTexture).
	Bool updateSkirt(WorldHeightMap *htMap, const std::vector<Int> &keys, const std::vector<ICoord2D> &origins, Int tilePixels);
	void setLOD(Int LOD);
	/// The Ground Relief option's relief of this atlas (TerrainRelief.h), RGBA8 at the atlas's size,
	/// and, when calm is asked for, the calm atlas the close-up grounds lie on (TerrainClose.h).
	Bool buildRelief(WorldHeightMap *htMap, std::vector<UnsignedByte> &relief, std::vector<UnsignedByte> *calm, Int &width, Int &height);
};


class AlphaTerrainTextureClass : public TextureClass
{
	W3DMPO_GLUE(AlphaTerrainTextureClass)
protected:
		virtual void Apply(unsigned int stage);
public:
		// Create texture for a height map.
		AlphaTerrainTextureClass(TextureClass *pBaseTex );

		// just use default destructor. ~TerrainTextureClass(void);

};

/** ***********************************************************************
**                             AlphaEdgeTextureClass
***************************************************************************/
class AlphaEdgeTextureClass : public TextureClass
{
	W3DMPO_GLUE(AlphaEdgeTextureClass)
protected:
	virtual void Apply(unsigned int stage);
	int update256(WorldHeightMap *htMap);///< Sets the pixels, and returns the actual height of the texture.

public:
		/// Create texture for a height map.
		AlphaEdgeTextureClass(int height, MipCountType mipLevelCount = MIP_LEVELS_3 );

		// just use default destructor. ~TerrainTextureClass(void);
public:
	int update(WorldHeightMap *htMap); ///< Sets the pixels, and returns the actual height of the texture.

};

class LightMapTerrainTextureClass : public TextureClass
{
	W3DMPO_GLUE(LightMapTerrainTextureClass)
protected:
		virtual void Apply(unsigned int stage);

public:
		// Create texture from a height map.
		LightMapTerrainTextureClass( AsciiString name, MipCountType mipLevelCount = MIP_LEVELS_ALL );

		// just use default destructor. 
};

class ScorchTextureClass : public TextureClass
{
	W3DMPO_GLUE(ScorchTextureClass)
protected:
		virtual void Apply(unsigned int stage);

public:
		// Create texture.
		ScorchTextureClass( MipCountType mipLevelCount = MIP_LEVELS_3 );

		// just use default destructor. ~ScorchTextureClass(void);
};

/// Battle Marks' crater: a bowl lit from the map's sun, made in code (GroundMarks::craterTexel) and drawn
/// as twice its grey times the ground, so 128 changes nothing.
class CraterTextureClass : public TextureClass
{
	W3DMPO_GLUE(CraterTextureClass)
protected:
		virtual void Apply(unsigned int stage);

public:
		CraterTextureClass(void);
		/// Draws the bowl again if the sun moved since; sun is the unit vector toward it.
		void bake(const Vector3 &sun);

private:
		Vector3 m_sun;
};

class CloudMapTerrainTextureClass : public TextureClass
{
	W3DMPO_GLUE(CloudMapTerrainTextureClass)
protected:
		virtual void Apply(unsigned int stage);

protected:
		float m_xSlidePerSecond ;	 ///< How far the clouds move per second.
		float m_ySlidePerSecond ;	 ///< How far the clouds move per second.
		int	  m_curTick;
		float m_xOffset;
		float m_yOffset;


public:
		// Large cloud bodies made by CloudShadowBake::bodies over TILES retail tiles, tinted by
		// TSCloudMed; under Classic one retail tile, as EA had it.
		CloudMapTerrainTextureClass( MipCountType mipLevelCount = MIP_LEVELS_ALL );

		// just use default destructor. ~TerrainTextureClass(void);

		void restore(void);

		// How many retail tiles the texture spans, which the cloud's texture matrix divides its
		// scale and its drift by (TerrainShader2Stage::updateNoise1): 1 until a texture is built.
		static Int tilesPerRepeat(void) { return s_tilesPerRepeat; }

		/// how dark the cloud shadow is, 1 as baked and 0 none, in sixteenths: the day and night cycle
		/// fades it over the turn to the night instead of switching it off
		void setStrength(Real strength);

private:
		static Int textureSide(void);
		void bake(void);
		static Int s_tilesPerRepeat;
		std::vector<UnsignedInt> m_baked;	///< level 0 as baked, taken the first time the strength moves
		Int m_strengthStep;								///< sixteenths of the strength the texture holds
};



#endif //TEXTURE_H

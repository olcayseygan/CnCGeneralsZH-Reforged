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

// FILE: W3DGrassBuffer.cpp
// Ground Foliage and Enhanced Grass share a placement grid, chunk cache logic and wind shader. See
// W3DGrassBuffer.h and FoliagePlacement.h.

#include "W3DDevice/GameClient/W3DGrassBuffer.h"
#include "W3DDevice/GameClient/GrassArt.h"
#include "W3DDevice/GameClient/ShrubArt.h"
#include "W3DDevice/GameClient/FoliagePlacement.h"
#include "W3DDevice/GameClient/TerrainSubdivide.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "W3DDevice/GameClient/W3DTreeBuffer.h"
#include "W3DDevice/GameLogic/W3DGhostObject.h"

#include "Common/FileSystem.h"
#include "Common/GameCommon.h"
#include "Common/Geometry.h"
#include "Common/GlobalData.h"
#include "Common/JobSystem.h"
#include "Lib/Clock.h"
#include "Common/MapObject.h"
#include "Common/TerrainTypes.h"
#include "Common/ThingTemplate.h"
#include "GameClient/GameClient.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Snow.h"
#include "GameClient/TerrainRoads.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/TerrainLogic.h"

#include <assetmgr.h>
#include <texture.h>
#include <surfaceclass.h>
#include "WW3D2/camera.h"
#include "WW3D2/dx8wrapper.h"
#include "WW3D2/dx11runtime.h"
#include "WW3D2/shader.h"
#include "WW3D2/ww3d.h"
#include "wwmath.h"
#include "d3dx9runtime.h"
#include "d3d8shadertranslate.h"
#include "Platform/RenderTypes.h"

#include <algorithm>
#include <string.h>

using namespace FoliagePlacement;

static_assert(ROCK_VARIANTS == 8 && ROCK_CORNERS == 12, "W3DGrassBuffer::m_rockCorners is sized for these");
static_assert(BUSH_VARIANTS == 6 && BUSH_CORNERS == 37, "W3DGrassBuffer::m_bushCorners is sized for these");

// Sizes are world units.  Infantry stand about twelve tall; a tuft comes to the knee.
#define GRASS_TEXTURE				"ReforgedFoliage.tga"
#define GRASS_TEXTURE_PATH	"Art/Textures/ReforgedFoliage.tga"
#define GRASS_SHADER_NAME		"shaders\\grass.vso"	///< what the Direct3D 11 backend knows this shader by
#define ATLAS_ROOT_ROW			246.0f	///< of a 256 cell: where a rooted card's roots are painted
#define TUFT_HEIGHT					5.5f		///< at scale one
#define TUFT_HALF_WIDTH			0.52f		///< of the height: an atlas cell is 256 wide and 246 to the root
#define TUFT_SINK						0.6f		///< a card's foot under the ground at each corner, so its cut edge never shows
#define FERN_HEIGHT					8.0f		///< big enough to read as a thicket under the trees
#define SAPLING_HEIGHT			13.0f
#define STUMP_HEIGHT				3.5f
#define LITTER_HALF					3.5f		///< at the largest; a patch is 0.6 to 1 of it
#define LITTER_TOWARD				0.65f		///< how far litter's hue goes toward the ground's own: shaded ground, not a spot
#define LITTER_LEVEL				0.8f		///< and its brightness, of the ground's
#define LEAFY_TOWARD				0.6f		///< how far a leafy bush card's hue goes toward the grass under it
#define LEAFY_LEVEL					0.85f		///< and its brightness, of the grass's: a darker clump, never lighter
#define LOG_HALF						6.0f		///< the log lies corner to corner, so about seventeen long
#define DEAD_TREE_HEIGHT		29.0f		///< at scale one: two to three tanks, so it reads from the default camera
// The whorl painting is the retail pines' olive as it stands (opaque mean about 120/130/68).  On white
// snow this frosts it toward their snowy firs' 150/158/135.
#define FIR_FROSTED					Vector3(1.25f, 1.21f, 2.0f)
#define FIR_WOOD						Vector3(1.1f, 1.06f, 1.08f)	///< the bleached bark to the retail pines' pale 167/156/147
#define FIR_DARK						0.8f		///< the drooping corners turned away from the sun
#define FIR_HEIGHT					49.0f		///< at scale one: the retail pines and firs stand 46 to 52
#define FIR_HEIGHT_SPREAD		0.24f		///< of the piece's scale's spread: 46 to 52 over the scales
// Foliage Quality's Ultra forest (FoliagePlacement::lushForestChance): the olive whorls taken to a deeper
// green, mixed heights of 39 to 59 so the canopy breaks up, and no fir within this many cells of the
// playable map, or the strip nearest the camera stands in front of the units at that edge
#define FIR_FOREST					Vector3(0.66f, 0.82f, 0.62f)
#define FIR_FOREST_SPREAD		0.8f
#define LUSH_FOREST_MARGIN	6
#define LUSH_GRASS_DENSITY	1.7f		///< Ultra's 3D grass: this many clumps for one
#define LUSH_GRASS_HEIGHT		1.75f		///< and this much taller
#define LUSH_LEAF_REACH		2.0f		///< a bush's outer leaves stay out to this many times High's camera span
#define LUSH_MEADOW_FLOWERS	0.62f		///< grass patches past this noise flower on Ultra, about one in five
#define LUSH_CHUNK_BUSHES		46			///< bushes a chunk, High's and Ultra's: their leaves still fit 16-bit indices
#define DEAD_BLEACH					1.3f		///< sun-bleached wood, over the bark painting
#define TREE_SINK						0.5f		///< a trunk's foot under the ground
#define BUSH_TINT						0.5f		///< how far a green bush takes the grass's hue under it
#define BUSH_BRIGHT					1.12f		///< and how much brighter it is for it
#define TWIG_HALF						3.5f		///< half the side of the flat card, at scale one
#define PEBBLE_HALF					2.3f
#define FLAT_LIFT						0.5f		///< a flat card over the drawn ground: what bends between its samples stays under it
#define FLAT_GRID						5				///< a flat card's vertices a side: under two units apart, inside the drawn half cells
#define STONE_RADIUS				2.2f		///< at scale one: about two units showing, under a soldier's knee
#define BOULDER_RADIUS			4.0f
#define BOULDER_BURY				0.3f		///< of the radius, further under for the quarter of the boulders half buried
#define FOOT_RISE						2.0f		///< how much higher a cliff or steep neighbour's middle stands for a cell to be its foot
#define ROCK_DROP						0.5f		///< of the radius: the most a rock's ground goes under the ground at its middle
#define ROCK_SINK						0.1f		///< of the radius, under the lowest ground beneath the rock
#define ROCK_CONTACT				0.6f		///< the light a rock keeps where it meets the ground
#define ROCK_DARK						0.45f		///< the light its side away from the sun keeps, of the lit side's
#define GROUND_TINT					0.6f		///< how far rocks and pebbles take the colour of the ground they lie on
#define ROOT_SHADE					0.65f		///< the roots' share of the light
// the bushes without 3D Grass: our domes and scrub cards (with it, Generals Modernized's ShrubArt)
#define BUSH_RADIUS					4.5f		///< at scale one: a round bush about nine across, so it reads from the default camera
#define BUSH_SQUASH					0.85f		///< its height against its radius
#define BUSH_SINK						0.3f
#define BUSH_CONTACT				0.85f		///< the light its ring on the ground keeps: darker read as a skirt
#define BUSH_UV_SPAN				2.1f		///< the canopy painting's width over the dome's: its edge, and its alpha, at the rim
#define BUSH_DARK						0.55f		///< the light its side away from the sun keeps
#define SCRUB_HEIGHT				12.0f		///< dry scrub's upright cards at scale one
#define SCRUB_HALF_WIDTH		0.6f
#define SCRUB_SINK					0.9f
#define NORMAL_TO_UP				0.5f		///< how far a card's normal goes from the ground's toward straight up
#define EDGE_FADE_CELLS			12			///< the heightmap's last cells, over which the cover thins to nothing
#define BIG_MESH_REACH			16.0f		///< how far a fir's tiers or a dead tree's branches lean past its chunk
#define LUSH_MESH_REACH			20.0f		///< and on Ultra, whose largest bush's leaf tips reach about 19
#define GUST_WAVE						220.0f	///< length of one gust across the field
#define SWAY_GAIN						2.5f		///< of the breeze's intensity: grass gives more than a tree
#define SWAY_MAX						0.7f		///< radians
#define SWAY_PERIOD_SHARE		0.6f		///< of the breeze's period: grass flutters faster than a tree sways
#define ROAD_MARGIN					5.0f
#define FOOTPRINT_MARGIN		3.0f
#define BRIDGE_RAMP_GAP			10.0f		///< ground this close under a bridge's deck is under its ends or ramps
#define DEFAULT_ROAD_WIDTH	30.0f
#define GRASS_ALPHAREF			0x80		///< the atlas is straight alpha cut at a half
#define GRASS_SUN_ALPHAREF	0x40		///< and in the sun's map, a quarter: endDraw invalidates the cached states, so the next draw sets its own

// The tree pass's shader: opaque, alpha tested, both faces, writes depth.
#define SC_GRASS ( SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_ENABLE, ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ONE, \
	ShaderClass::DSTBLEND_ZERO, ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE, ShaderClass::TEXTURING_ENABLE, \
	ShaderClass::ALPHATEST_ENABLE, ShaderClass::CULL_MODE_DISABLE, \
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE) )

static ShaderClass grassShader(SC_GRASS);

// Multiply the destination by one minus the shrouded coverage. Leave the terrain's
// depth intact. This blend is also excluded from sun receivers on both renderers.
static ShaderClass contactShader(SHADE_CNST(ShaderClass::PASS_LEQUAL, ShaderClass::DEPTH_WRITE_DISABLE,
	ShaderClass::COLOR_WRITE_ENABLE, ShaderClass::SRCBLEND_ZERO, ShaderClass::DSTBLEND_ONE_MINUS_SRC_COLOR,
	ShaderClass::FOG_DISABLE, ShaderClass::GRADIENT_MODULATE, ShaderClass::SECONDARY_GRADIENT_DISABLE,
	ShaderClass::TEXTURING_ENABLE, ShaderClass::ALPHATEST_DISABLE, ShaderClass::CULL_MODE_DISABLE,
	ShaderClass::DETAILCOLOR_DISABLE, ShaderClass::DETAILALPHA_DISABLE));

namespace
{
	Kind kindOf(TerrainClass terrainClass)
	{
		switch (terrainClass)
		{
		case TERRAIN_GRASS:
		case TERRAIN_ACCENT_GRASS:
		case TERRAIN_FIELD:
			return KIND_FULL;
		case TERRAIN_SWISS_1:
		case TERRAIN_SWISS_2:
		case TERRAIN_SWISS_3:
		case TERRAIN_EASTERN_EUROPE_1:
		case TERRAIN_EASTERN_EUROPE_2:
		case TERRAIN_EASTERN_EUROPE_3:
			return KIND_REGION;
		case TERRAIN_COBBLESTONE_GRASS:
		case TERRAIN_BEACH_PARK:
			return KIND_SPARSE;
		default:
			return KIND_NONE;
		}
	}

	/// What bare ground a class is; the vague ones are read by name.
	Bare bareOf(TerrainClass terrainClass, const char *name, Bool grassy)
	{
		switch (terrainClass)
		{
		case TERRAIN_DESERT_1:
		case TERRAIN_DESERT_2:
		case TERRAIN_DESERT_3:
		case TERRAIN_LIVE_DESERT:
		case TERRAIN_DRY_DESERT:
		case TERRAIN_SAND:
		case TERRAIN_ACCENT_SAND:
		case TERRAIN_TROPICAL_BEACH:
			return BARE_DESERT;
		case TERRAIN_DIRT:
			return BARE_DIRT;
		case TERRAIN_ROCK:
		case TERRAIN_ACCENT_ROCK:
		case TERRAIN_RUGGED_MOUNTAIN:
		case TERRAIN_CLIFF:
			return BARE_ROCKY;
		case TERRAIN_SNOW_1:
		case TERRAIN_SNOW_2:
		case TERRAIN_SNOW_3:
		case TERRAIN_RUGGED_SNOW:
		case TERRAIN_FLAT_SNOW:
			return BARE_SNOW;
		case TERRAIN_GRASS:
		case TERRAIN_ACCENT_GRASS:
		case TERRAIN_FIELD:
		case TERRAIN_COBBLESTONE_GRASS:
		case TERRAIN_BEACH_PARK:
			return BARE_NONE;
		case TERRAIN_ASPHALT:
		case TERRAIN_CONCRETE:
		case TERRAIN_URBAN:
		case TERRAIN_RESIDENTIAL:
		case TERRAIN_CHINA:
		case TERRAIN_WOOD:
		case TERRAIN_BLEND_EDGES:
			return BARE_PAVED;
		case TERRAIN_TRANSITION:
			return bareByName(name, BARE_DIRT);
		default:
			// the Swiss and Eastern Europe sets, and anything the table does not name
			return grassy ? BARE_NONE : bareByName(name, terrainClass == TERRAIN_NONE ? BARE_NONE : BARE_DIRT);
		}
	}

	/// A footprint as the grid sees it: a turned box, or the bounding circle of anything round.
	Int clearGeometry(Grid &grid, const Coord3D &pos, const GeometryInfo &geom, Real angle, Range *range)
	{
		if (geom.getGeomType() == GEOMETRY_BOX)
			return clearBox(grid, pos.x, pos.y, geom.getMajorRadius() + FOOTPRINT_MARGIN,
				geom.getMinorRadius() + FOOTPRINT_MARGIN, angle, range);
		const Real r = geom.getBoundingCircleRadius() + FOOTPRINT_MARGIN;
		return clearCapsule(grid, pos.x, pos.y, pos.x, pos.y, r, range);
	}

	/// A bridge's footprint: the box its four corners make, FOOTPRINT_MARGIN wider each way (a model need not
	/// be centred on the line it was drawn along), cleared only where the ground comes within BRIDGE_RAMP_GAP
	/// of the deck, which is its ends and ramps resting on it.  A valley floor far under the span keeps its cover.
	void clearBridge(Grid &grid, Bridge *bridge)
	{
		BridgeInfo info;
		bridge->getBridgeInfo(&info);
		const Real cx = (info.fromLeft.x + info.fromRight.x + info.toLeft.x + info.toRight.x) * 0.25f;
		const Real cy = (info.fromLeft.y + info.fromRight.y + info.toLeft.y + info.toRight.y) * 0.25f;
		const Real alongX = (info.toLeft.x + info.toRight.x - info.fromLeft.x - info.fromRight.x) * 0.5f;
		const Real alongY = (info.toLeft.y + info.toRight.y - info.fromLeft.y - info.fromRight.y) * 0.5f;
		const Real acrossX = info.fromLeft.x - info.fromRight.x, acrossY = info.fromLeft.y - info.fromRight.y;
		const Real length = sqrtf(alongX * alongX + alongY * alongY);
		const Real width = sqrtf(acrossX * acrossX + acrossY * acrossY);
		if (length <= 0.0f || width <= 0.0f || TheTerrainLogic == NULL) {
			return;
		}
		const Real c = alongX / length, s = alongY / length;
		const Real halfX = length * 0.5f + FOOTPRINT_MARGIN, halfY = width * 0.5f + FOOTPRINT_MARGIN;
		const Real ex = fabsf(c) * halfX + fabsf(s) * halfY, ey = fabsf(s) * halfX + fabsf(c) * halfY;
		const Range r = cellRange(grid, cx - ex, cy - ey, cx + ex, cy + ey);
		for (Int j = r.loY; j <= r.hiY; ++j) {
			for (Int i = r.loX; i <= r.hiX; ++i) {
				Coord3D at;
				at.x = grid.originX + (i + 0.5f) * grid.cellSize;
				at.y = grid.originY + (j + 0.5f) * grid.cellSize;
				at.z = 0.0f;
				const Real u = (at.x - cx) * c + (at.y - cy) * s, v = -(at.x - cx) * s + (at.y - cy) * c;
				if (fabsf(u) <= halfX && fabsf(v) <= halfY
						&& bridge->getBridgeHeight(&at, NULL) - TheTerrainLogic->getGroundHeight(at.x, at.y) <= BRIDGE_RAMP_GAP) {
					clearCell(grid, i, j);
				}
			}
		}
	}

	/// W3DTreeBuffer::doLighting without the vertex colour: the map's terrain lights on one normal.
	UnsignedInt lightOn(const Vector3 &normal, Real scale)
	{
		const GlobalData::TerrainLighting *lights = TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay];
		Real r = lights[0].ambient.red, g = lights[0].ambient.green, b = lights[0].ambient.blue;
		for (Int i = 0; i < MAX_GLOBAL_LIGHTS; i++) {
			Vector3 dir(lights[i].lightPos.x, lights[i].lightPos.y, lights[i].lightPos.z);
			dir.Normalize();
			Real shade = -Vector3::Dot_Product(dir, normal);
			if (shade > 1.0f) shade = 1.0f;
			if (shade < 0.0f) shade = 0.0f;
			r += shade * lights[i].diffuse.red;
			g += shade * lights[i].diffuse.green;
			b += shade * lights[i].diffuse.blue;
		}
		r = WWMath::Clamp(r * scale, 0.0f, 1.0f);
		g = WWMath::Clamp(g * scale, 0.0f, 1.0f);
		b = WWMath::Clamp(b * scale, 0.0f, 1.0f);
		return 0xFF000000u | (REAL_TO_UNSIGNEDINT(r * 255.0f) << 16) | (REAL_TO_UNSIGNEDINT(g * 255.0f) << 8) | REAL_TO_UNSIGNEDINT(b * 255.0f);
	}

	/// A lit colour times a tint, each channel.
	UnsignedInt tinted(UnsignedInt colour, const Vector3 &tint)
	{
		const Real r = WWMath::Clamp(((colour >> 16) & 0xFF) * tint.X, 0.0f, 255.0f);
		const Real g = WWMath::Clamp(((colour >> 8) & 0xFF) * tint.Y, 0.0f, 255.0f);
		const Real b = WWMath::Clamp((colour & 0xFF) * tint.Z, 0.0f, 255.0f);
		return 0xFF000000u | (REAL_TO_UNSIGNEDINT(r) << 16) | (REAL_TO_UNSIGNEDINT(g) << 8) | REAL_TO_UNSIGNEDINT(b);
	}

	/// The ground's colour where a rock or pebble lies (its tile's average), as a tint: the ground's
	/// hue, some of its darkness, GROUND_TINT of the way from white.  Grey stone on warm sand read as a
	/// stain; tinted it belongs to the map.
	Vector3 groundTint(WorldHeightMap *map, Real x, Real y)
	{
		RGBColor c;
		map->getTerrainColorAt(x, y, &c);
		Real top = c.red > c.green ? c.red : c.green;
		if (c.blue > top) top = c.blue;
		if (top < 0.05f) {
			return Vector3(1.0f, 1.0f, 1.0f);
		}
		const Real level = (0.55f + 0.45f * top) / top;
		const Vector3 hue(c.red * level, c.green * level, c.blue * level);
		return Vector3(1.0f, 1.0f, 1.0f) * (1.0f - GROUND_TINT) + hue * GROUND_TINT;
	}

	/// A pebble's or stone's tint on a cliff's scatter (FoliagePlacement::scatterTint): grey-olive, under
	/// the rock's brightness.  texel is the mean luminance of the painting it multiplies.
	Vector3 scatterGroundTint(WorldHeightMap *map, Real x, Real y, Real texel)
	{
		RGBColor c;
		map->getTerrainColorAt(x, y, &c);
		const float ground[3] = { c.red, c.green, c.blue };
		float out[3];
		scatterTint(ground, texel, out);
		return Vector3(out[0], out[1], out[2]);
	}

	/// The atlas's stone paintings' mean luminance over their opaque texels, measured 2026-12-02.
	Real stoneTexel(Int atlasCell)
	{
		return atlasCell == ATLAS_PEBBLES ? 0.445f : (atlasCell == ATLAS_SANDSTONE ? 0.574f : (atlasCell == ATLAS_BASALT ? 0.267f : 0.531f));
	}

	/// A stone's or boulder's painting on a cliff's shelves and moderate rock and at its foot: sandstone only
	/// where the ground under it reads tan.  EA files olive ground as desert too (Bombardment Beach's
	/// GrassMediumType27olive and GrassLargeType2), and it put orange sandstone loaves on green slopes.
	Int cliffStoneCell(WorldHeightMap *map, Real x, Real y, Int rockAtlas, const UnsignedByte *cell)
	{
		if (rockAtlas != ATLAS_SANDSTONE || (scatterTier(cell) < SCATTER_SHELF && (cell[BYTE_FLAGS] & CF_CLIFF_FOOT) == 0)) {
			return rockAtlas;
		}
		RGBColor c;
		map->getTerrainColorAt(x, y, &c);
		return cliffRock(REAL_TO_INT(c.red * 255.0f), REAL_TO_INT(c.green * 255.0f), REAL_TO_INT(c.blue * 255.0f)) == ROCK_SANDSTONE
			? ATLAS_SANDSTONE : ATLAS_GRANITE;
	}

	/// A green bush's tint: the grass's hue under it at full brightness, BUSH_TINT of the way from
	/// white, a little brighter, so it reads as living green and not as a dead patch.
	Vector3 bushTint(WorldHeightMap *map, Real x, Real y)
	{
		RGBColor c;
		map->getTerrainColorAt(x, y, &c);
		Real top = c.red > c.green ? c.red : c.green;
		if (c.blue > top) top = c.blue;
		if (top < 0.05f) {
			return Vector3(1.0f, 1.0f, 1.0f);
		}
		const Vector3 hue(c.red / top, c.green / top, c.blue / top);
		return (Vector3(1.0f, 1.0f, 1.0f) * (1.0f - BUSH_TINT) + hue * BUSH_TINT) * BUSH_BRIGHT;
	}

	/// A card painting's tint on the ground under it (FoliagePlacement::paintingTint), from that painting's
	/// opaque mean, measured off the atlas 2026-12-03.  Leaf and needle litter at LITTER_LEVEL, so a grove's
	/// floor reads as the same ground in shade: the old tint (white towards the ground darkened to 0.7)
	/// left the leaves at about a third of the ground's brightness, dark discs under every tree.  A leafy
	/// or berry bush card at LEAFY_LEVEL of its grass.
	Vector3 cardTint(WorldHeightMap *map, Real x, Real y, Int atlasCell)
	{
		static const float leafy[3] = { 0.293f, 0.341f, 0.156f }, berry[3] = { 0.280f, 0.325f, 0.168f };
		static const float leaves[3] = { 0.275f, 0.216f, 0.133f }, needles[3] = { 0.346f, 0.230f, 0.139f };
		const float *paint = atlasCell == ATLAS_SHRUB_LEAFY ? leafy : (atlasCell == ATLAS_SHRUB_BERRY ? berry
			: (atlasCell == ATLAS_NEEDLE_LITTER ? needles : leaves));
		const Bool litter = atlasCell == ATLAS_LEAF_LITTER || atlasCell == ATLAS_NEEDLE_LITTER;
		RGBColor c;
		map->getTerrainColorAt(x, y, &c);
		const float ground[3] = { c.red, c.green, c.blue };
		float out[3];
		paintingTint(ground, paint, litter ? LITTER_TOWARD : LEAFY_TOWARD, litter ? LITTER_LEVEL : LEAFY_LEVEL, out);
		return Vector3(out[0], out[1], out[2]);
	}

	/// A rock face: the ground's own light, falling to ROCK_DARK of it on the side away from the sun,
	/// so a stone has a shadowed side instead of the ambient-flat grey it was; then tint and shade.
	UnsignedInt lightRock(const Vector3 &normal, const Vector3 &tint, Real shade, Real dark = ROCK_DARK, Real *exposure = NULL)
	{
		const GlobalData::TerrainLighting *lights = TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay];
		Vector3 sun(lights[0].lightPos.x, lights[0].lightPos.y, lights[0].lightPos.z);
		sun.Normalize();
		const Real facing = WWMath::Clamp(-Vector3::Dot_Product(sun, normal), 0.0f, 1.0f);
		if (exposure) *exposure = facing;
		const Real light = (dark + (1.0f - dark) * facing) * shade;
		return tinted(lightOn(Vector3(0.0f, 0.0f, 1.0f), 1.0f), tint * light);
	}

	/// The cell's slope from the drawn map's corners, bent upShare of the way toward straight up.
	Vector3 cellNormal(WorldHeightMap *map, Int x, Int y, Real upShare)
	{
		const Real h00 = map->getHeight(x, y) * MAP_HEIGHT_SCALE, h10 = map->getHeight(x + 1, y) * MAP_HEIGHT_SCALE;
		const Real h01 = map->getHeight(x, y + 1) * MAP_HEIGHT_SCALE, h11 = map->getHeight(x + 1, y + 1) * MAP_HEIGHT_SCALE;
		Vector3 normal(-((h10 - h00) + (h11 - h01)) * 0.5f, -((h01 - h00) + (h11 - h10)) * 0.5f, MAP_XY_FACTOR);
		normal.Normalize();
		normal = normal * (1.0f - upShare) + Vector3(0.0f, 0.0f, upShare);
		normal.Normalize();
		return normal;
	}

	/// An atlas cell's corners in texture space, half a texel in.
	void atlasCorners(Int cell, Real &u0, Real &v0, Real &u1, Real &v1)
	{
		const Real atlasU = 1.0f / (256.0f * ATLAS_COLUMNS), atlasV = 1.0f / (256.0f * ATLAS_ROWS);
		const Int col = cell % ATLAS_COLUMNS, row = cell / ATLAS_COLUMNS;
		u0 = (col * 256 + 0.5f) * atlasU;
		u1 = (col * 256 + 255.5f) * atlasU;
		v0 = (row * 256 + 0.5f) * atlasV;
		v1 = (row * 256 + 255.5f) * atlasV;
	}

	void putVertex(VertexFormatXYZNDUV1 &v, Real x, Real y, Real z, Real sway, Real root, UnsignedInt colour, Real u, Real t)
	{
		v.x = x;
		v.y = y;
		v.z = z;
		v.nx = sway;		// Trees.vso: c[8 + type], c8 being still
		v.ny = 1.0f;		// the colour factor
		v.nz = root;		// z - root is the vertex's sway amplitude
		v.diffuse = colour;
		v.u1 = u;
		v.v1 = t;
	}

	struct GrassPaint
	{
		const UnsignedByte *rgb = NULL;
		BladeStyle style = NO_BLADES;
		UnsignedByte alpha[4] = {};
		Bool flip = FALSE;

		Vector3 colour(Real u, Real v) const
		{
			// One quadrant of the tile's 16x16 BGRA mip. Each quadrant is one map cell.
			if (!rgb) return Vector3(0, 0, 0);
			const UnsignedByte *p = rgb + 4 * (16 * min(7, (Int)(8*v)) + min(7, (Int)(8*u)));
			return Vector3(p[2], p[1], p[0]) * (1.0f / 255);
		}
	};

	struct GrassCell
	{
		GrassPaint paint[3];
		Int x, y;
		Bool planted;
		UnsignedInt light;
		Real canopy;
		Real bushU, bushV, bushRadius;
	};
}

struct W3DGrassBuffer::BladeBake
{
	Slot *slot = NULL;
	Bool field = FALSE;
	Bool packsRoots = FALSE;	///< the device's program finds a blade's root in its colour factor (engineshader.cpp)
	Real share = 1;						///< of its clumps, those to upload
	Int x0 = 0, y0 = 0;				///< the patch's first cell
	Vector3 sun;
	BladeShade shade{MAP_XY_FACTOR, 0, 0};
	Int contactCells = 0;
	Int clumps = 0;						///< Slot::clumps to be
	std::vector<GrassCell> cells;
	GrassArt::Mesh clump;
	std::vector<VertexFormatXYZNDUV1> vertices;
	std::vector<UnsignedShort> indices;
	std::vector<UnsignedInt> ends;	///< Slot::ends to be

	/// The most a patch can take, so that no worker has to allocate (JobSystem.h).
	BladeBake()
	{
		vertices.reserve(65535);
		indices.reserve(65535);
		ends.reserve(max(GrassDetail::PATCH_CELLS * GrassDetail::PATCH_CELLS * GrassDetail::ROUNDS,
			BLADE_CELLS * BLADE_CELLS * GrassDetail::DENSE_ROUNDS));
		clump.vertices.reserve(128);
		clump.indices.reserve(256);
	}
};

W3DGrassBuffer::W3DGrassBuffer(BaseHeightMapRenderObjClass *terrain) :
	m_terrain(terrain),
	m_classifiedMap(NULL),
	m_anyFoliage(FALSE),
	m_seenObjectID(INVALID_ID),
	m_width(0),
	m_height(0),
	m_border(0),
	m_chunksX(0),
	m_chunksY(0),
	m_replacedTufts(FALSE),
	m_bladesWithProps(FALSE),
	m_vertexShader(NULL),
	m_vertexDeclaration(NULL),
	m_deviceFailed(FALSE),
	m_texture(NULL),
	m_white(NULL),
	m_textureMissing(FALSE),
	m_drawFrame(0),
	m_contentVersion(-1),
	m_breezeForDraw(),
	m_pauseForDraw(FALSE),
	m_swayDirX(1.0f),
	m_swayDirY(0.0f),
	m_phase(0.0f),
	m_lastPhaseFrame(0)
{
	for (Int v = 0; v < ROCK_VARIANTS; v++) {
		rockCorners(v, m_rockCorners[v]);
	}
	for (Int v = 0; v < BUSH_VARIANTS; v++) {
		bushCorners(v, m_bushCorners[v]);
	}
	for (Int v = 0; v < DEAD_TREE_VARIANTS; v++) {
		deadTreeMesh(v, m_deadTrees[v]);
	}
	for (Int v = 0; v < FIR_VARIANTS; v++) {
		firMesh(v, m_firs[v]);
	}
}

W3DGrassBuffer::~W3DGrassBuffer(void)
{
	putOutFires();
	freeGrassBuffers();
	REF_PTR_RELEASE(m_texture);
}

/** A picture that can draw the grass at all, fixed at startup: not Classic, not -headless, and on
Windows the Direct3D 11 frame.  -d3d9 gets none: there setShroudTex rewrites the stage's coordinate
index, so the shroud lands wrong, Trees.vso has no distance fold, so the ring's edge pops, and the
grass paints over the tree and decal shadows.  SDL3 draws it. */
Bool W3DGrassBuffer::available(void)
{
	if (TheGlobalData == NULL || TheGlobalData->m_headless || TheGlobalData->m_classicGraphics) {
		return FALSE;
	}
#if defined(_WIN32)
	return Direct3D11_Present_Is_Enabled();
#else
	return TRUE;
#endif
}

Bool W3DGrassBuffer::wanted(void)
{
	return available() && TheGlobalData->m_groundFoliage;
}

Bool W3DGrassBuffer::drawable(void) const
{
	return available() && (TheGlobalData->m_groundFoliage || TheGlobalData->m_enhancedGrass)
		&& m_terrain != NULL && m_terrain->terrainSubdivided();
}

void W3DGrassBuffer::classifyIfWanted(WorldHeightMap *map, const W3DTreeBuffer *trees)
{
	if (map == NULL || !drawable() || TheGlobalData->m_loadScreenRender) {
		return;	// not while the load screen draws: the map's water and objects may be half in
	}
	if (map != m_classifiedMap) {
		classify(map, trees);
		clearStructures();	// switched on mid-match: what was built since the load
	}
	syncLush();
	// The terrain census also records which chunks need props with 3D grass on.
	if (TheGlobalData->m_groundFoliage && m_propChunks.empty() && !m_cells.empty()) logCounts();
}

void W3DGrassBuffer::syncLush(void)
{
	if (m_lush == TheGlobalData->m_lushFoliage) return;
	m_lush = TheGlobalData->m_lushFoliage;
	const Int cells = m_lush ? LUSH_CHUNK_CELLS : CHUNK_CELLS;
	if (cells != m_chunkCells) {
		setChunkGrid(cells);
		// every baked key names a chunk of the old grid: the cover is gone until the new one bakes
		for (Slot &slot : m_slots) releaseSlot(slot);
	}
	// the census again, the draw reading it this frame: the forest fills chunks that held nothing
	if (!m_propChunks.empty()) logCounts();
	// the old cover keeps drawing while it rebakes, as a wind change does; a chunk that held nothing
	// was never baked and is now visited through the census
	dirtyAll();
}

Bool W3DGrassBuffer::pieceHere(Int x, Int y, Piece piece, const UnsignedByte *cell) const
{
	Bool lush = m_lush;
	if (lush && piece == PIECE_FIR && (cell[BYTE_KIND] & KIND_BORDER)) {
		const Int outside = max(max(m_border - x, x - (m_width - 2 - m_border)), max(m_border - y, y - (m_height - 2 - m_border)));
		lush = outside > LUSH_FOREST_MARGIN;
	}
	const Int offset = piece == PIECE_SHRUB ? m_border : 0;
	return piecePresent(x - offset, y - offset, piece, cell, lush);
}

void W3DGrassBuffer::takeGrid(const W3DGrassBuffer &from)
{
	clear();
	m_classifiedMap = from.m_classifiedMap;
	m_anyFoliage = from.m_anyFoliage;
	m_seenObjectID = from.m_seenObjectID;
	m_cells = from.m_cells;
	m_unseenBlasts = from.m_unseenBlasts;
	// a cell burnt through in the fog is bare when seen, the fire itself does not come along
	for (const BurningCell &burning : from.m_burning) {
		if (burning.age >= burning.total) {
			const ICoord2D cell = { burning.x, burning.y };
			m_unseenBlasts.push_back(cell);
		}
	}
	m_propChunks = from.m_propChunks;
	m_bladeStyles = from.m_bladeStyles;
	m_bladeChunks = from.m_bladeChunks;
	m_fieldChunks = from.m_fieldChunks;
	m_width = from.m_width;
	m_height = from.m_height;
	m_border = from.m_border;
	m_chunksX = from.m_chunksX;
	m_chunksY = from.m_chunksY;
	// the census was laid on this grid
	m_chunkCells = from.m_chunkCells;
	m_lush = from.m_lush;
}

void W3DGrassBuffer::setChunkGrid(Int cells)
{
	m_chunkCells = cells;
	m_chunksX = (m_width + cells - 1) / cells;
	m_chunksY = (m_height + cells - 1) / cells;
}

void W3DGrassBuffer::clear(void)
{
	m_classifiedMap = NULL;
	m_anyFoliage = FALSE;
	m_seenObjectID = INVALID_ID;
	m_cells.clear();
	putOutFires();
	m_burnState.clear();
	m_unseenBlasts.clear();
	m_propChunks.clear();
	m_bladeStyles.clear();
	m_bladeChunks.clear();
	m_fieldChunks.clear();
	m_presses.clear();
	m_trodden.clear();
	Direct3D11_Set_Trodden_Grass_Map(NULL, 0, 0);	// it was this map's size
	for (Slot &slot : m_fieldSlots) releaseSlot(slot);
	for (Slot &slot : m_bladeSlots) releaseSlot(slot);
	m_width = m_height = m_border = m_chunksX = m_chunksY = 0;
	for (Slot &slot : m_slots) releaseSlot(slot);
	m_slots.clear();
	m_drawSlots.clear();
}

void W3DGrassBuffer::releaseSlot(Slot &slot)
{
	REF_PTR_RELEASE(slot.contact);
	slot.contactCells = 0;
	REF_PTR_RELEASE(slot.vb);
	REF_PTR_RELEASE(slot.ib);
	slot.vbCapacity = 0;
	slot.ibCapacity = 0;
	slot.key = -1;
	memset(slot.groups, 0, sizeof(slot.groups));
	slot.ends.clear();
}

void W3DGrassBuffer::freeGrassBuffers(void)
{
	for (Slot &slot : m_slots) releaseSlot(slot);
	REF_PTR_RELEASE(m_shrubLeaf);
	for (Slot &slot : m_bladeSlots) releaseSlot(slot);
	for (Slot &slot : m_fieldSlots) releaseSlot(slot);
	REF_PTR_RELEASE(m_white);
	REF_PTR_RELEASE(m_tufts);
	if (m_vertexShader) {
		m_vertexShader->Release();
		m_vertexShader = NULL;
	}
	if (m_vertexDeclaration) {
		m_vertexDeclaration->Release();
		m_vertexDeclaration = NULL;
	}
	m_deviceFailed = FALSE;
}

Bool W3DGrassBuffer::liesDown(void) const
{
	return TheGlobalData->m_enhancedGrass && !m_bladeChunks.empty() && drawable() && Direct3D11_Present_Is_Enabled();
}

Bool W3DGrassBuffer::bladesGrowAt(Real cellX, Real cellY) const
{
	const Int x = REAL_TO_INT_FLOOR(cellX), y = REAL_TO_INT_FLOOR(cellY);
	if (x < 0 || y < 0 || x >= m_width || y >= m_height) return FALSE;
	const Int across = (m_width + BLADE_CELLS - 1) / BLADE_CELLS;
	return m_bladeChunks[y / BLADE_CELLS * across + x / BLADE_CELLS].cells > 0;
}

void W3DGrassBuffer::press(const Vector3 &from, const Vector3 &to, Real halfWidth, Real weight)
{
	const size_t MOST_WAITING = 8192;	// while no grass is drawn nothing else empties the list
	const Real cells = 1.0f / MAP_XY_FACTOR;
	const Real border = (Real)m_border;
	const TerrainSnow::Tracks::Press tread = { from.X * cells + border, from.Y * cells + border,
		to.X * cells + border, to.Y * cells + border, halfWidth * cells, weight };
	if (m_presses.size() < MOST_WAITING && (bladesGrowAt(tread.ax, tread.ay) || bladesGrowAt(tread.bx, tread.by)))
		m_presses.push_back(tread);
}

void W3DGrassBuffer::stepTrodden(void)
{
	const UnsignedInt RISE_STEP_MS = 60;	// 127 of them: the heaviest tank's track is gone in under eight seconds
	const Int RISING_PATCHES = 24;				// a frame, each eight cells a side; the rest take their turn in the next
	const Int SENT_PATCHES = 32;
	const UnsignedInt UNSEEN_MS = 1000;		// a minimised game ticks on and draws nothing: those presses are old
	const UnsignedInt now = WW3D::Get_Sync_Time();
	if (now - m_troddenAt > UNSEEN_MS) m_presses.clear();
	m_troddenAt = now;
	m_trodden.fall(now, RISE_STEP_MS, RISING_PATCHES);	// before the presses, so what is held down does not stir
	if (!m_presses.empty()) {
		if (m_trodden.empty()) m_trodden.reset(m_width, m_height, TerrainSnow::LEAN_CHANNELS);
		for (Int band = 0; band < m_trodden.bands(); ++band) {
			m_trodden.pressBand(m_presses.data(), m_presses.size(), band, now);
		}
		m_trodden.joinBands();
		m_presses.clear();
	}
	if (m_trodden.isQuiet()) return;
	// the first press of a map, or a new device
	if (!Direct3D11_Holds_Trodden_Grass()
		&& !Direct3D11_Set_Trodden_Grass_Map(m_trodden.texels(), m_trodden.width(), m_trodden.height())) return;
	const TerrainSnow::Tracks &trodden = m_trodden;
	m_trodden.send([&trodden](int x, int y, int width, int height) {
		Direct3D11_Update_Trodden_Grass(trodden.texelsAt(x, y), trodden.width() * TerrainSnow::LEAN_CHANNELS, x, y, width, height);
	}, SENT_PATCHES);
}

void W3DGrassBuffer::GrassPatch::include(Real bottom, Real top)
{
	if (!cells || bottom < low) low = bottom;
	if (!cells || top > high) high = top;
	++cells;
}

//-------------------------------------------------------------------------------------------------
/** The grid.  Once a map, at its load, so TheTerrainLogic's water is read while no tick runs. */
//-------------------------------------------------------------------------------------------------
void W3DGrassBuffer::classify(WorldHeightMap *map, const W3DTreeBuffer *trees)
{
	if (map == NULL || map == m_classifiedMap || !available()) {
		return;	// a picture that never draws grass (-headless, Classic, -d3d9) never pays for the grid
	}
	clear();
	m_classifiedMap = map;
	m_width = map->getXExtent();
	m_height = map->getYExtent();
	m_border = map->getBorderSizeInline();
	setChunkGrid(m_chunkCells);
	m_cells.assign((size_t)m_width * m_height * CELL_BYTES, 0);

	// WorldHeightMap names this class a friend for these
	const Short *tiles = map->m_tileNdxes;
	const Short *blends = map->m_blendTileNdxes;
	const Short *extraBlends = map->m_extraBlendTileNdxes;
	const Short *cliffInfo = map->m_cliffInfoNdxes;
	const TBlendTileInfo *blendTiles = map->m_blendedTiles;
	const TBlendTileInfo *extraBlendTiles = map->m_extraBlendedTiles;
	if (tiles == NULL || m_width < 2 || m_height < 2) {
		return;
	}

	// tile -> what grows on it, through the tile's Terrain.ini class
	struct TileInfo { UnsignedByte grass, stones, twigs, rock, known, bare, light; };
	TileInfo tileInfo[NUM_SOURCE_TILES];
	memset(tileInfo, 0, sizeof(tileInfo));
	m_bladeStyles.assign(NUM_SOURCE_TILES, NO_BLADES);
	const Int numClasses = min(map->m_numTextureClasses, (Int)NUM_TEXTURE_CLASSES);
	const TXTextureClass *classes = map->m_textureClasses;
	for (Int i = 0; i < numClasses; i++) {
		if (classes[i].firstTile < 0) {
			continue;
		}
		TerrainType *terrain = TheTerrainTypes ? TheTerrainTypes->findTerrain(classes[i].name) : NULL;	// a map may name one its data lacks
		const char *name = classes[i].name.str();
		const Bool named = nameHasGrass(name);
		const TerrainClass terrainClass = terrain != NULL ? terrain->getClass() : TERRAIN_NONE;
		TileInfo info = {};
		info.grass = terrain != NULL ? kindDensity(kindOf(terrainClass), named) : (named ? 255 : 0);
		// the class's painting, its tiles mipped to one texel each as getTerrainColorAt reads them (BGRA)
		Int sum[3] = { 0, 0, 0 }, painted = 0;
		const Int lastTile = min(classes[i].firstTile + classes[i].numTiles, (Int)NUM_SOURCE_TILES);
		for (Int t = classes[i].firstTile; t < lastTile; t++) {
			TileData *tile = map->getSourceTile(t);
			const UnsignedByte *texel = tile ? tile->getRGBDataForWidth(1) : NULL;
			if (texel) {
				sum[0] += texel[2]; sum[1] += texel[1]; sum[2] += texel[0];
				++painted;
			}
		}
		const Bare classBare = bareOf(terrainClass, name, info.grass == 255);
		const Bare bare = painted ? cliffNamedBare(classBare, name, sum[0] / painted, sum[1] / painted, sum[2] / painted) : classBare;
		info.stones = stoneDensity(bare);
		info.twigs = twigDensity(info.grass, bare);
		info.rock = (UnsignedByte)rockOf(bare, name);
		info.known = 1;
		info.bare = (UnsignedByte)bare;
		Int samples = 0, red = 0, green = 0, blue = 0;
		for (Int t = classes[i].firstTile; t < lastTile; t++) {
			tileInfo[t] = info;
			// the tile's painting mipped to one texel, as getTerrainColorAt reads it: its brightness
			TileData *tile = map->getSourceTile(t);
			const UnsignedByte *texel = tile ? tile->getRGBDataForWidth(1) : NULL;
			tileInfo[t].light = texel ? (UnsignedByte)((texel[2] * 77 + texel[1] * 150 + texel[0] * 29) >> 8) : 0;	// BGRA
			if (named && texel) {
				red += texel[2];
				green += texel[1];
				blue += texel[0];
				++samples;
			}
		}
		if (samples) {
			const Real scale = 1.0f / (255 * samples);
			const BladeStyle style = bladeStyle(name, red * scale, green * scale, blue * scale);
			std::fill(m_bladeStyles.begin() + classes[i].firstTile, m_bladeStyles.begin() + lastTile, style);
		}
	}
	TileInfo none;
	memset(&none, 0, sizeof(none));

	for (Int y = 0; y < m_height - 1; y++) {
		for (Int x = 0; x < m_width - 1; x++) {
			const Int ndx = y * m_width + x;
			// the heightmap's last EDGE_FADE_CELLS lose more cells the nearer the edge, everything a cell
			// grows with them (the border's dead trees and firs too), so the cover ends in a ragged fringe and
			// not a straight line where the land past the edge carries on bare
			const Int edgeCells = min(min(x, y), min(m_width - 2 - x, m_height - 2 - y));
			if (edgeCells < EDGE_FADE_CELLS
					&& unit(hash(x, y, SALT_KIND + 0x42)) * EDGE_FADE_CELLS >= edgeCells + 0.5f) {
				continue;
			}
			const Int baseTile = tiles[ndx] >> 2;
			const TileInfo &base = (baseTile >= 0 && baseTile < NUM_SOURCE_TILES) ? tileInfo[baseTile] : none;
			const Short b = blends ? blends[ndx] : 0;
			const Bool hasOverlay = b > 0 && b < NUM_BLEND_TILES;
			const Int overlayTile = hasOverlay ? blendTiles[b].blendNdx >> 2 : -1;
			const TileInfo &overlay = (overlayTile >= 0 && overlayTile < NUM_SOURCE_TILES) ? tileInfo[overlayTile] : none;
			const Short e = extraBlends ? extraBlends[ndx] : 0;
			const Bool hasExtra = e > 0 && e < NUM_BLEND_TILES;
			const Int extraTile = hasExtra ? extraBlendTiles[e].blendNdx >> 2 : -1;
			const TileInfo &extra = (extraTile >= 0 && extraTile < NUM_SOURCE_TILES) ? tileInfo[extraTile] : none;

			// Both alpha passes index the same blend table in WorldHeightMap::getExtraAlphaUVData.
			const Int third = hasExtra && e < map->m_numBlendedTiles ? blendTiles[e].blendNdx >> 2 : -1;
			const Bool blades = (baseTile >= 0 && baseTile < NUM_SOURCE_TILES && m_bladeStyles[baseTile])
				|| (overlayTile >= 0 && overlayTile < NUM_SOURCE_TILES && m_bladeStyles[overlayTile])
				|| (third >= 0 && third < NUM_SOURCE_TILES && m_bladeStyles[third]);
			UnsignedByte *cell = &m_cells[(size_t)ndx * CELL_BYTES];
			const UnsignedByte grass = blendMean(base.grass, hasOverlay, overlay.grass, hasExtra, extra.grass);
			const UnsignedByte stones = blendMean(base.stones, hasOverlay, overlay.stones, hasExtra, extra.stones);
			const UnsignedByte twigs = blendMean(base.twigs, hasOverlay, overlay.twigs, hasExtra, extra.twigs);
			const UnsignedByte rock = base.known ? base.rock : overlay.rock;
			const UnsignedByte light = blendMean(base.light, hasOverlay, overlay.light, hasExtra, extra.light);
			const Bool cliff = map->getCliffState(x, y);
			const Real h00 = map->getHeight(x, y) * MAP_HEIGHT_SCALE, h10 = map->getHeight(x + 1, y) * MAP_HEIGHT_SCALE;
			const Real h01 = map->getHeight(x, y + 1) * MAP_HEIGHT_SCALE, h11 = map->getHeight(x + 1, y + 1) * MAP_HEIGHT_SCALE;
			// a face the pathfinder still lets units onto (a cliff texture, or a slope under its 9.8
			// units a cell): nothing on it, and its foot is where the open ground starts below it
			const Bool steep = !cliff && ((cliffInfo && cliffInfo[ndx] != 0) || tooSteep(h00, h10, h01, h11, MAP_XY_FACTOR));
			// the base tile's bare ground, and the border strip outside the playable map
			const Bool border = x < m_border || y < m_border || x >= m_width - 1 - m_border || y >= m_height - 1 - m_border;
			// grass blended with rock and no dirt or sand keeps green bushes (KIND_ROCK_EDGE)
			const TileInfo *layers[3] = { &base, hasOverlay ? &overlay : NULL, hasExtra ? &extra : NULL };
			Bool rockLayer = FALSE, dryLayer = FALSE;
			for (Int l = 0; l < 3; l++) {
				if (layers[l] && layers[l]->known) {
					rockLayer = rockLayer || layers[l]->bare == BARE_ROCKY;
					dryLayer = dryLayer || layers[l]->bare == BARE_DESERT || layers[l]->bare == BARE_DIRT
						|| layers[l]->rock == ROCK_SANDSTONE;	// sandstone is dry ground, as dryGround reads it
				}
			}
			const UnsignedByte kind = (UnsignedByte)((base.known ? base.bare : overlay.bare) | (border ? KIND_BORDER : 0)
				| ((rockLayer && !dryLayer) ? KIND_ROCK_EDGE : 0));
			if (!blades && grass == 0 && stones == 0 && twigs == 0 && !cliff && !steep) {
				if (border && TheTerrainLogic
					&& TheTerrainLogic->isUnderwater((x - m_border + 0.5f) * MAP_XY_FACTOR, (y - m_border + 0.5f) * MAP_XY_FACTOR)) {
					continue;	// no tree on the sea bed past the map's edge
				}
				cell[BYTE_FLAGS] = rock;	// a cliff's foot may still gather stones of it
				cell[BYTE_KIND] = kind;
				cell[BYTE_LIGHT] = light;
				continue;
			}
			if (TheTerrainLogic
				&& TheTerrainLogic->isUnderwater((x - m_border + 0.5f) * MAP_XY_FACTOR, (y - m_border + 0.5f) * MAP_XY_FACTOR)) {
				continue;
			}
			cell[BYTE_FLAGS] = rock;
			cell[BYTE_KIND] = kind;
			cell[BYTE_LIGHT] = light;
			if (cliff || steep) {
				// the class's own cover stays off it and the boulders gather at its foot; what grows on it
				// is its scatter, by how steep it is, from its own grass and the grass round it
				// (flagNeighbours), and a face past FACE_SPAN holds none
				cell[BYTE_FLAGS] |= cliff ? CF_CLIFF : CF_STEEP;
				if (!tooSteep(h00, h10, h01, h11, MAP_XY_FACTOR * LEDGE_SPAN / MAX_SLOPE)) {
					cell[BYTE_FLAGS] |= CF_LEDGE;
				}
				if (tooSteep(h00, h10, h01, h11, MAP_XY_FACTOR * FACE_SPAN / MAX_SLOPE)) {
					cell[BYTE_KIND] |= KIND_FACE;
				}
				cell[BYTE_SCATTER] = grass;
				continue;
			}
			if (blades) {
				cell[BYTE_BLADES] = 1;
				const Real lo = min(min(h00,h01),min(h10,h11)), hi = max(max(h00,h01),max(h10,h11));
				auto mark = [&](std::vector<GrassPatch> &patches, Int side) {
					const Int across = (m_width + side - 1) / side;
					if (patches.empty()) patches.resize(across * ((m_height + side - 1) / side));
					patches[(y / side) * across + x / side].include(lo,hi);
				};
				mark(m_bladeChunks, BLADE_CELLS);
				mark(m_fieldChunks, GrassDetail::PATCH_CELLS);
			}
			cell[BYTE_GRASS] = grass;
			cell[BYTE_STONES] = stones;
			cell[BYTE_TWIGS] = twigs;
		}
	}
	flagNeighbours(map);
	addGroves(trees);
	clearRoadsAndMapStructures();
}

//-------------------------------------------------------------------------------------------------
/** The flags a cell takes from its neighbours: the foot of a cliff, and where grass meets bare ground.
	A foot is open ground beside a cliff or a steep cell, never a steep cell itself: a scree band
	under a cliff pushes the foot out to where the ground levels, and nothing sits on the face.  And
	only below it: the open ground at a cliff's top edge is no foot, since a rock there would be
	sunk to the ground at the bottom of the drop.  That top edge is the rim instead, and it and every
	cliff or steep cell short of a face learn the grass round them for their scatter. */
//-------------------------------------------------------------------------------------------------
void W3DGrassBuffer::flagNeighbours(WorldHeightMap *map)
{
	// a cell's middle height, the mean of its corners
	#define CELL_MEAN(cx, cy) ((map->getHeight(cx, cy) + map->getHeight((cx) + 1, cy) + map->getHeight(cx, (cy) + 1) \
		+ map->getHeight((cx) + 1, (cy) + 1)) * (MAP_HEIGHT_SCALE * 0.25f))
	// the densest grass the open ground within SCATTER_REACH of a cell grows, or its own scatter's if more:
	// what a cliff's shelves and its rim take their share of
	auto grassRound = [this](Int x, Int y, UnsignedByte own) {
		for (Int ny = max(0, y - SCATTER_REACH); ny <= min(m_height - 2, y + SCATTER_REACH); ny++) {
			for (Int nx = max(0, x - SCATTER_REACH); nx <= min(m_width - 2, x + SCATTER_REACH); nx++) {
				own = max(own, m_cells[((size_t)ny * m_width + nx) * CELL_BYTES + BYTE_GRASS]);
			}
		}
		return own;
	};
	for (Int y = 0; y < m_height - 1; y++) {
		for (Int x = 0; x < m_width - 1; x++) {
			UnsignedByte *cell = &m_cells[((size_t)y * m_width + x) * CELL_BYTES];
			if (cell[BYTE_FLAGS] & (CF_CLIFF | CF_STEEP)) {
				if ((cell[BYTE_KIND] & KIND_FACE) == 0) {
					cell[BYTE_SCATTER] = grassRound(x, y, cell[BYTE_SCATTER]);
				}
				continue;
			}
			const Real here = CELL_MEAN(x, y);
			const Bool grassy = cell[BYTE_GRASS] != 0;
			Bool foot = FALSE, edge = FALSE, hug = FALSE, rim = FALSE;
			for (Int dy = -1; dy <= 1; dy++) {
				for (Int dx = -1; dx <= 1; dx++) {
					const Int nx = x + dx, ny = y + dy;
					if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= m_width - 1 || ny >= m_height - 1) {
						continue;
					}
					const UnsignedByte *other = &m_cells[((size_t)ny * m_width + nx) * CELL_BYTES];
					if (other[BYTE_FLAGS] & CF_CLIFF) {
						hug = TRUE;	// hard against ground no unit can take, its top or its foot
					}
					if (other[BYTE_FLAGS] & (CF_CLIFF | CF_STEEP)) {
						const Real there = CELL_MEAN(nx, ny);
						if (there > here + FOOT_RISE) {
							foot = TRUE;	// the face rises from here
						} else if (there < here - FOOT_RISE) {
							rim = TRUE;		// it drops away from here
						}
					} else if ((dx == 0 || dy == 0) && (other[BYTE_GRASS] != 0) != grassy) {
						edge = TRUE;
					}
				}
			}
			const Bool empty = cell[BYTE_GRASS] == 0 && cell[BYTE_STONES] == 0 && cell[BYTE_TWIGS] == 0;
			if ((foot || hug) && empty && TheTerrainLogic
				&& TheTerrainLogic->isUnderwater((x - m_border + 0.5f) * MAP_XY_FACTOR, (y - m_border + 0.5f) * MAP_XY_FACTOR)) {
				foot = hug = FALSE;	// a cliff standing in the water keeps its stones and trees out of it
			}
			if (foot) {
				cell[BYTE_FLAGS] |= CF_CLIFF_FOOT;
			}
			if (hug) {
				cell[BYTE_KIND] |= KIND_HUG;
			}
			if (rim && !foot) {
				cell[BYTE_KIND] |= KIND_RIM;	// a grass cap edging the rock, flowers in it
				cell[BYTE_SCATTER] = grassRound(x, y, cell[BYTE_GRASS]);
			}
			if (edge) {
				cell[BYTE_FLAGS] |= CF_EDGE;
			}
		}
	}
	// what nothing will ever stand on keeps no rock either, so a clear's count means something
	for (size_t i = 0; i < m_cells.size(); i += CELL_BYTES) {
		if ((m_cells[i + BYTE_FLAGS] & (CF_CLIFF | CF_CLIFF_FOOT | CF_STEEP)) == 0 && m_cells[i + BYTE_GRASS] == 0
			&& m_cells[i + BYTE_STONES] == 0 && m_cells[i + BYTE_TWIGS] == 0
			&& (m_cells[i + BYTE_KIND] & (KIND_HUG | KIND_BORDER)) == 0) {
			m_cells[i + BYTE_FLAGS] = 0;
		}
	}
	#undef CELL_MEAN
}

//-------------------------------------------------------------------------------------------------
/** The trees over every cell: how many of the batched trees stand within GROVE_RADIUS of its middle,
	and whether most of them are conifers.  That is what a grove's floor grows from (FoliagePlacement's
	litter, ferns, saplings, logs and stumps, and the thinner grass under the canopy). */
//-------------------------------------------------------------------------------------------------
void W3DGrassBuffer::addGroves(const W3DTreeBuffer *trees)
{
	if (trees == NULL || m_cells.empty()) {
		return;
	}
	std::vector<UnsignedByte> conifers((size_t)m_width * m_height, 0);
	const Int reach = (Int)ceilf(GROVE_RADIUS / MAP_XY_FACTOR);
	Int counted = 0;
	for (Int i = 0; i < trees->getNumTrees(); i++) {
		Vector3 at;
		Bool conifer = FALSE;
		if (!trees->getTreeForFoliage(i, &at, &conifer)) {
			continue;
		}
		++counted;
		const Int tx = (Int)floorf(at.X / MAP_XY_FACTOR) + m_border, ty = (Int)floorf(at.Y / MAP_XY_FACTOR) + m_border;
		for (Int y = ty - reach; y <= ty + reach; y++) {
			for (Int x = tx - reach; x <= tx + reach; x++) {
				if (x < 0 || y < 0 || x >= m_width - 1 || y >= m_height - 1) {
					continue;
				}
				const Real dx = (x - m_border + 0.5f) * MAP_XY_FACTOR - at.X, dy = (y - m_border + 0.5f) * MAP_XY_FACTOR - at.Y;
				if (dx * dx + dy * dy > GROVE_RADIUS * GROVE_RADIUS) {
					continue;
				}
				UnsignedByte *cell = &m_cells[((size_t)y * m_width + x) * CELL_BYTES];
				if (cell[BYTE_CANOPY] < 255) {
					cell[BYTE_CANOPY]++;
					if (conifer) {
						conifers[(size_t)y * m_width + x]++;
					}
				}
			}
		}
	}
	for (size_t i = 0; i < conifers.size(); i++) {
		UnsignedByte *cell = &m_cells[i * CELL_BYTES];
		if (cell[BYTE_CANOPY] != 0 && conifers[i] * 2 > cell[BYTE_CANOPY]) {
			cell[BYTE_FLAGS] |= CF_CONIFER;
		}
	}
	DEBUG_LOG(("GROUNDFOLIAGE %d trees make the groves\n", counted));
}

//-------------------------------------------------------------------------------------------------
/** What the map grows, per kind, for the log, and whether there is anything to draw at all. */
//-------------------------------------------------------------------------------------------------
void W3DGrassBuffer::logCounts(void)
{
	Int counts[PIECE_KINDS];
	memset(counts, 0, sizeof(counts));
	Int cells = 0;
	m_propChunks.assign((size_t)m_chunksX * m_chunksY, 0);
	for (Int y = 0; y < m_height - 1; y++) {
		for (Int x = 0; x < m_width - 1; x++) {
			const UnsignedByte *cell = &m_cells[((size_t)y * m_width + x) * CELL_BYTES];
			if (cell[BYTE_GRASS] == 0 && cell[BYTE_STONES] == 0 && cell[BYTE_TWIGS] == 0 && cell[BYTE_FLAGS] == 0
				&& (cell[BYTE_KIND] & ~KIND_ROCK_EDGE) == 0) {
				continue;
			}
			++cells;
			for (Int k = 0; k < MAX_TUFTS_PER_CELL; k++) {
				counts[PIECE_TUFT] += tuftPresent(x, y, k, tuftDensity(cell)) ? 1 : 0;
			}
			for (Int p = PIECE_SHRUB; p < PIECE_KINDS; p++) {
				if (pieceHere(x, y, (Piece)p, cell)) {
					counts[p]++;
					m_propChunks[(size_t)(y / m_chunkCells) * m_chunksX + x / m_chunkCells] = 1;
				}
			}
		}
	}
	Int total = 0;
	for (Int p = 0; p < PIECE_KINDS; p++) {
		total += counts[p];
	}
	m_anyFoliage = total > 0;
	DEBUG_LOG(("GROUNDFOLIAGE %d of %d cells: %d tufts, %d shrubs, %d twigs, %d pebbles, %d stones, %d boulders, "
		"%d litter, %d ferns, %d saplings, %d logs, %d stumps, %d dead trees, %d firs\n",
		cells, m_width * m_height, counts[PIECE_TUFT], counts[PIECE_SHRUB], counts[PIECE_TWIGS],
		counts[PIECE_PEBBLES], counts[PIECE_STONE], counts[PIECE_BOULDER], counts[PIECE_LITTER],
		counts[PIECE_FERN], counts[PIECE_SAPLING], counts[PIECE_LOG], counts[PIECE_STUMP],
		counts[PIECE_DEAD_TREE], counts[PIECE_FIR]));
}

//-------------------------------------------------------------------------------------------------
/** The map's own roads, by the pairs of points W3DRoadBuffer::addMapObjects reads, the structures
	it places, and the ground under its bridges' ends and ramps (clearBridge). */
//-------------------------------------------------------------------------------------------------
void W3DGrassBuffer::clearRoadsAndMapStructures(void)
{
	Grid grid = { &m_cells[0], m_width, m_height, MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, CELL_BYTES };
	for (MapObject *obj = MapObject::getFirstMapObject(); obj; obj = obj->getNext()) {
		if (obj->getFlag(FLAG_ROAD_POINT1)) {
			MapObject *obj2 = obj->getNext();
			if (obj2 == NULL) {
				break;
			}
			if (!obj2->getFlag(FLAG_ROAD_POINT2)) {
				continue;
			}
			Real width = DEFAULT_ROAD_WIDTH;
			TerrainRoadType *road = TheTerrainRoads ? TheTerrainRoads->findRoad(obj->getName()) : NULL;
			if (road) {
				width = road->getRoadWidth();
			}
			clearCapsule(grid, obj->getLocation()->x, obj->getLocation()->y, obj2->getLocation()->x, obj2->getLocation()->y,
				width * 0.5f + ROAD_MARGIN);
			continue;
		}
		const ThingTemplate *tmpl = obj->getThingTemplate();
		if (tmpl && tmpl->isKindOf(KINDOF_STRUCTURE)) {
			clearGeometry(grid, *obj->getLocation(), tmpl->getTemplateGeometryInfo(), obj->getAngle(), NULL);
		}
	}
	// a bridge's ends and ramps rest on the ground, and tufts and stones came up through their stone
	for (Bridge *bridge = TheTerrainLogic ? TheTerrainLogic->getFirstBridge() : NULL; bridge; bridge = bridge->getNext()) {
		clearBridge(grid, bridge);
	}
}

void W3DGrassBuffer::clearFootprint(const Coord3D *pos, const GeometryInfo &geom, Real angle)
{
	if (m_cells.empty() || pos == NULL) {
		return;
	}
	Grid grid = { &m_cells[0], m_width, m_height, MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, CELL_BYTES };
	Range range;
	if (clearGeometry(grid, *pos, geom, angle, &range) > 0) {
		dirtyCells(range.loX, range.loY, range.hiX, range.hiY);
	}
}

// Burning grass.  Every number a cell burns by is spread by its own hash, and each of its eight
// neighbours gets one chance at its own moment, a corner less often than a side, so the front runs
// ragged instead of square by square.  The flame stands somewhere inside the cell, not on its middle,
// at its own size.  What it leaves is a thin scatter of its grass, often on a burn mark, not a clean square.
static const Real GRASS_BURN_SECONDS_LEAST = 1.6f;
static const Real GRASS_BURN_SECONDS_SPREAD = 2.6f;
static const Real GRASS_CATCH_EARLIEST_SHARE = 0.15f;	///< of its burn, the first a neighbour may catch
static const Real GRASS_CATCH_SPREAD_SHARE = 0.7f;
static const Int GRASS_SPREAD_GENERATIONS = 6;
static const UnsignedInt GRASS_SIDE_CHANCE = 170;		///< of 255, a side neighbour catching
static const UnsignedInt GRASS_CORNER_CHANCE = 90;		///< of 255, a corner one
static const size_t MAX_GRASS_FLAMES = 160;
static const UnsignedInt GRASS_FLAME_CHANCE = 200;		///< of 255, a cell showing a flame at all; the rest smoulder unseen
static const UnsignedInt GRASS_SMOKE_CHANCE = 70;		///< of 255, a cell sending up smoke
static const UnsignedInt GRASS_MARK_CHANCE = 150;		///< of 255, a cell leaving a burn mark
static const UnsignedInt GRASS_KEEPS_SOME_CHANCE = 60;	///< of 255, a burnt cell keeping a little grass at all
static const UnsignedInt GRASS_LEFT_MOST = 70;			///< of 255, the most of its grass such a cell keeps
static const Int GRASS_TREE_GENERATION = 2;		///< a tree the grass lit spreads to fewer trees than one a flame hit
static const char *const GRASS_FIRE_SYSTEM = "SmolderingFire";
static const char *const GRASS_SMOKE_SYSTEM = "SmolderingSmoke";

static UnsignedInt grassFireHash(Int x, Int y, Int salt)
{
	UnsignedInt h = (UnsignedInt)x * 73856093u ^ (UnsignedInt)y * 19349663u ^ (UnsignedInt)salt * 83492791u;
	h ^= h >> 13;
	h *= 0x5BD1E995u;
	h ^= h >> 15;
	return h;
}

static Real grassFireUnit(Int x, Int y, Int salt)
{
	return (Real)(grassFireHash(x, y, salt) & 0xFFFF) / 65535.0f;
}

static UnsignedInt startGrassSystem(const char *templateName, const Coord3D &where, Real size)
{
	const ParticleSystemTemplate *look = TheParticleSystemManager ? TheParticleSystemManager->findTemplate(templateName) : NULL;
	ParticleSystem *made = look ? TheParticleSystemManager->createParticleSystem(look) : NULL;
	if (made == NULL) {
		return INVALID_PARTICLE_SYSTEM_ID;
	}
	// the burn is never saved, so a loaded save or a replay seek must not bring its flames back
	made->setSaveable(FALSE);
	made->setPosition(&where);
	made->setSizeMultiplier(size);
	return made->getSystemID();
}

void W3DGrassBuffer::blast(const Vector3 &at, Real radius)
{
	if (m_cells.empty() || radius <= 0.0f) {
		return;
	}
	Grid grid = { &m_cells[0], m_width, m_height, MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, CELL_BYTES };
	Range range;
	const Int cleared = clearBlast(grid, at.X, at.Y, radius, [this](Int x, Int y) { return isCellInSight(x, y); },
		[this](Int x, Int y) {
			if (burnState(x, y) != CELL_BLOWN_OFF) {	// a nuke's ring asks again every frame
				burnState(x, y) = CELL_BLOWN_OFF;
				const ICoord2D cell = { x, y };
				m_unseenBlasts.push_back(cell);
			}
		}, &range);
	if (cleared > 0) {
		dirtyCells(range.loX, range.loY, range.hiX, range.hiY);
	}
}

/** The ground a blast bared in the fog, bare from when the player sees it: before that it told him of the fight. */
void W3DGrassBuffer::clearSeenBlasts(void)
{
	if (m_cells.empty()) {
		return;
	}
	Grid grid = { &m_cells[0], m_width, m_height, MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, CELL_BYTES };
	settleSites(m_unseenBlasts, [this](const ICoord2D &cell) {
		return isCellInSight(cell.x, cell.y) ? SITE_KNOWN : SITE_UNSEEN;
	}, [this, &grid](const ICoord2D &cell) {
		if (clearCell(grid, cell.x, cell.y))
			dirtyCells(cell.x, cell.y, cell.x, cell.y);
	});
}

Bool W3DGrassBuffer::isCellInSight(Int x, Int y) const
{
	return BaseHeightMapRenderObjClass::isInSight((x - m_border + 0.5f) * MAP_XY_FACTOR, (y - m_border + 0.5f) * MAP_XY_FACTOR);
}

UnsignedByte &W3DGrassBuffer::burnState(Int x, Int y)
{
	if (m_burnState.size() != (size_t)m_width * m_height) {
		m_burnState.assign((size_t)m_width * m_height, 0);
	}
	return m_burnState[(size_t)y * m_width + x];
}

void W3DGrassBuffer::ignite(const Vector3 &at, Real radius)
{
	if (m_cells.empty()) {
		return;
	}
	Grid grid = { &m_cells[0], m_width, m_height, MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, -m_border * MAP_XY_FACTOR, CELL_BYTES };
	// a flame narrower than a cell still lights the cell it lands in
	const Real reach = max(radius, 0.5f * MAP_XY_FACTOR);
	const Range range = cellRange(grid, at.X - reach, at.Y - reach, at.X + reach, at.Y + reach);
	for (Int y = range.loY; y <= range.hiY; ++y) {
		for (Int x = range.loX; x <= range.hiX; ++x) {
			const Real dx = grid.originX + (x + 0.5f) * MAP_XY_FACTOR - at.X;
			const Real dy = grid.originY + (y + 0.5f) * MAP_XY_FACTOR - at.Y;
			if (dx * dx + dy * dy <= reach * reach + 0.5f * MAP_XY_FACTOR * MAP_XY_FACTOR) {
				igniteCell(x, y, 0);
			}
		}
	}
}

void W3DGrassBuffer::igniteCell(Int x, Int y, Int generation)
{
	if (x < 0 || y < 0 || x >= m_width || y >= m_height) {
		return;
	}
	const UnsignedByte *cell = &m_cells[((size_t)y * m_width + x) * CELL_BYTES];
	if (cell[BYTE_GRASS] == 0 && cell[BYTE_TWIGS] == 0) {
		return;	// bare, rock or burnt already
	}
	if (burnState(x, y) != 0) {
		return;
	}
	burnState(x, y) = CELL_CAUGHT;
	BurningCell burning;
	burning.x = x;
	burning.y = y;
	burning.start = TheGameLogic ? TheGameLogic->getFrame() : 0;
	burning.age = 0;
	burning.total = REAL_TO_UNSIGNEDINT((GRASS_BURN_SECONDS_LEAST + GRASS_BURN_SECONDS_SPREAD * grassFireUnit(x, y, 1)) * LOGICFRAMES_PER_SECOND);
	burning.fireSystem = INVALID_PARTICLE_SYSTEM_ID;
	burning.smokeSystem = INVALID_PARTICLE_SYSTEM_ID;
	burning.generation = generation;
	burning.tried = 0;
	burning.shown = FALSE;	// stepBurning lights it, where the player sees it
	burning.over = FALSE;
	m_burning.push_back(burning);
}

void W3DGrassBuffer::showFire(BurningCell &burning, Bool shown)
{
	burning.shown = shown;
	if (!shown) {
		--m_cellsShown;
		for (UnsignedInt *system : { &burning.fireSystem, &burning.smokeSystem }) {
			if (*system != INVALID_PARTICLE_SYSTEM_ID) {
				TheParticleSystemManager->destroyParticleSystemByID((ParticleSystemID)*system);
			}
			*system = INVALID_PARTICLE_SYSTEM_ID;
		}
		return;
	}
	const Int x = burning.x, y = burning.y;
	const UnsignedByte *cell = &m_cells[((size_t)y * m_width + x) * CELL_BYTES];
	if (m_cellsShown++ < MAX_GRASS_FLAMES && TheTerrainLogic) {
		Coord3D where;
		where.x = (x - m_border + 0.1f + 0.8f * grassFireUnit(x, y, 2)) * MAP_XY_FACTOR;
		where.y = (y - m_border + 0.1f + 0.8f * grassFireUnit(x, y, 3)) * MAP_XY_FACTOR;
		where.z = TheTerrainLogic->getGroundHeight(where.x, where.y);
		// thick grass burns taller than a thin edge
		const Real thick = cell[BYTE_GRASS] / 255.0f;
		if ((grassFireHash(x, y, 4) & 0xFF) < GRASS_FLAME_CHANCE) {
			burning.fireSystem = startGrassSystem(GRASS_FIRE_SYSTEM, where, 0.45f + 0.5f * thick + 0.45f * grassFireUnit(x, y, 5));
		}
		if ((grassFireHash(x, y, 6) & 0xFF) < GRASS_SMOKE_CHANCE) {
			burning.smokeSystem = startGrassSystem(GRASS_SMOKE_SYSTEM, where, 0.4f + 0.4f * grassFireUnit(x, y, 7));
		}
	}
}

void W3DGrassBuffer::stepBurning(W3DTreeBuffer *trees)
{
	if (m_burning.empty()) {
		return;
	}
	const UnsignedInt now = TheGameClient ? TheGameClient->getFrame() : 0;
	const Bool paused = (TheGameLogic && TheGameLogic->isGamePaused()) || TheScriptEngine->isTimeFrozenScript()
		|| TheScriptEngine->isTimeFrozenDebug();
	if (paused || now == m_lastBurnStepFrame) {
		return;
	}
	m_lastBurnStepFrame = now;
	// a cell counts logic frames, so it burns as long when a replay seek draws one frame in thirty
	const UnsignedInt logicNow = TheGameLogic ? TheGameLogic->getFrame() : now;

	static const Int NEIGHBOUR_X[8] = { 1, -1, 0, 0, 1, 1, -1, -1 };
	static const Int NEIGHBOUR_Y[8] = { 0, 0, 1, -1, 1, -1, 1, -1 };
	// igniteCell appends while this walks, so it goes by index over the cells that were burning
	const size_t burningBefore = m_burning.size();
	for (size_t i = 0; i < burningBefore; ++i) {
		BurningCell burning = m_burning[i];
		const UnsignedInt before = burning.age;
		burning.age = logicNow - burning.start;
		const Real total = (Real)burning.total;
		// In the fog it burns, spreads and burns through unseen: no flames there, and the ground stays as
		// the player last saw it until he sees it again.
		const Bool inSight = isCellInSight(burning.x, burning.y);
		const Bool show = inSight && burning.age < burning.total;
		if (show != burning.shown) {
			showFire(burning, show);
		}
		for (Int n = 0; n < 8; ++n) {
			if (burning.tried & (1 << n)) {
				continue;
			}
			const Int nx = burning.x + NEIGHBOUR_X[n];
			const Int ny = burning.y + NEIGHBOUR_Y[n];
			const UnsignedInt catchAt = REAL_TO_UNSIGNEDINT(total * (GRASS_CATCH_EARLIEST_SHARE
				+ GRASS_CATCH_SPREAD_SHARE * grassFireUnit(nx * 7 + burning.x, ny * 7 + burning.y, 8)));
			if (burning.age < catchAt) {
				continue;
			}
			burning.tried |= (UnsignedByte)(1 << n);
			const UnsignedInt chance = n < 4 ? GRASS_SIDE_CHANCE : GRASS_CORNER_CHANCE;
			if (burning.generation < GRASS_SPREAD_GENERATIONS
					&& (grassFireHash(nx, ny, burning.x * 3 + burning.y) & 0xFF) < chance) {
				igniteCell(nx, ny, burning.generation + 1);
			}
		}
		if (trees && before < burning.total / 2 && burning.age >= burning.total / 2) {
			const Vector3 middle((burning.x - m_border + 0.5f) * MAP_XY_FACTOR, (burning.y - m_border + 0.5f) * MAP_XY_FACTOR, 0.0f);
			trees->igniteTrees(middle, 0.5f * MAP_XY_FACTOR, GRASS_TREE_GENERATION);
		}
		if (burning.age >= burning.total && inSight) {
			burning.over = TRUE;
			UnsignedByte *cell = &m_cells[((size_t)burning.y * m_width + burning.x) * CELL_BYTES];
			const UnsignedInt keep = grassFireHash(burning.x, burning.y, 9) % (GRASS_LEFT_MOST + 1);
			// any grass left grows the forest floor's shrubs and ferns back, so most cells keep none
			const Bool keepsSome = (grassFireHash(burning.x, burning.y, 15) & 0xFF) < GRASS_KEEPS_SOME_CHANCE;
			cell[BYTE_GRASS] = keepsSome ? (UnsignedByte)(cell[BYTE_GRASS] * keep / 255) : 0;
			cell[BYTE_TWIGS] = 0;
			cell[BYTE_BLADES] = 0;
			cell[BYTE_SCATTER] = 0;
			// cell by cell: one box over two fires far apart would rebuild every chunk between them
			dirtyCells(burning.x, burning.y, burning.x, burning.y);
			if (m_terrain && (grassFireHash(burning.x, burning.y, 10) & 0xFF) < GRASS_MARK_CHANCE && TheTerrainLogic) {
				const Real mx = (burning.x - m_border + grassFireUnit(burning.x, burning.y, 11)) * MAP_XY_FACTOR;
				const Real my = (burning.y - m_border + grassFireUnit(burning.x, burning.y, 12)) * MAP_XY_FACTOR;
				m_terrain->addGroundMark(Vector3(mx, my, TheTerrainLogic->getGroundHeight(mx, my)),
					(0.6f + 0.7f * grassFireUnit(burning.x, burning.y, 13)) * MAP_XY_FACTOR,
					grassFireHash(burning.x, burning.y, 14) % GroundMarks::BURN_KINDS);
			}
		}
		m_burning[i] = burning;
	}
	size_t kept = 0;
	for (size_t i = 0; i < m_burning.size(); ++i) {
		if (!m_burning[i].over) {
			m_burning[kept++] = m_burning[i];
		}
	}
	m_burning.resize(kept);
}

void W3DGrassBuffer::putOutFires(void)
{
	for (const BurningCell &burning : m_burning) {
		if (burning.fireSystem != INVALID_PARTICLE_SYSTEM_ID && TheParticleSystemManager) {
			TheParticleSystemManager->destroyParticleSystemByID((ParticleSystemID)burning.fireSystem);
		}
		if (burning.smokeSystem != INVALID_PARTICLE_SYSTEM_ID && TheParticleSystemManager) {
			TheParticleSystemManager->destroyParticleSystemByID((ParticleSystemID)burning.smokeSystem);
		}
	}
	m_burning.clear();
	m_cellsShown = 0;
}

void W3DGrassBuffer::clearStructures(void)
{
	clearStructuresFrom(INVALID_ID);
	// grass coming up through a building in the fog would tell the player that it is no more
	if (TheGhostObjectManager) {
		static_cast<W3DGhostObjectManager *>(TheGhostObjectManager)->forEachGoneStructure([this](const GhostObject &ghost) {
			const GeometryInfo geom(ghost.getGeometryType(), ghost.getGeometrySmall(), 0.0f, ghost.getGeometryMajorRadius(),
				ghost.getGeometryMinorRadius());
			clearFootprint(ghost.getParentPosition(), geom, ghost.getParentAngle());
		});
	}
}

/** BuildAssistant tells the terrain of a player's placement, and nothing tells it of a structure a
	script, an OCL or a reinforcement made, so those kept the grass under them.  Logic's IDs only rise,
	so a counter that moved is the only sign worth a walk, and the walk clears only the newer ones. */
void W3DGrassBuffer::clearNewStructures(void)
{
	if (m_cells.empty() || TheGameLogic == NULL || TheGameLogic->getObjectIDCounter() == m_seenObjectID) {
		return;
	}
	clearStructuresFrom(m_seenObjectID);
}

void W3DGrassBuffer::clearStructuresFrom(ObjectID first)
{
	if (m_cells.empty() || TheGameLogic == NULL) {
		return;
	}
	for (Object *obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject()) {
		if (obj->getID() >= first && obj->isKindOf(KINDOF_STRUCTURE)) {
			m_terrain->clearOnceKnown(obj, FALSE);
		}
	}
	m_seenObjectID = TheGameLogic->getObjectIDCounter();
}

void W3DGrassBuffer::dirtyCells(Int loX, Int loY, Int hiX, Int hiY)
{
	if (loX > hiX || loY > hiY) {
		return;
	}
	// A newly placed building has to clear both levels before either draws.
	auto invalidate = [&](auto &slots, Int side) {
		const Int across = (m_width + side - 1) / side;
		for (Slot &slot : slots) {
			if (slot.key < 0) continue;
			const Int cx = slot.key % across, cy = slot.key / across;
			if (cx >= loX / side && cx <= hiX / side && cy >= loY / side && cy <= hiY / side)
				slot.key = -1;
		}
	};
	invalidate(m_bladeSlots, BLADE_CELLS);
	invalidate(m_fieldSlots, GrassDetail::PATCH_CELLS);
	// a rock baked into the next chunk can reach a cell or so across the line
	const Int cx0 = max(0, loX - 1) / m_chunkCells, cx1 = (hiX + 1) / m_chunkCells;
	const Int cy0 = max(0, loY - 1) / m_chunkCells, cy1 = (hiY + 1) / m_chunkCells;
	for (Slot &slot : m_slots) {
		const Int key = slot.key;
		if (key < 0) {
			continue;
		}
		const Int cx = key % m_chunksX, cy = key / m_chunksX;
		if (cx >= cx0 && cx <= cx1 && cy >= cy0 && cy <= cy1) {
			slot.dirty = TRUE;
		}
	}
}

void W3DGrassBuffer::dirtyAll(void)
{
	for (Slot &slot : m_bladeSlots) slot.dirty = TRUE;
	for (Slot &slot : m_fieldSlots) slot.dirty = TRUE;
	for (Slot &slot : m_slots) if (slot.key >= 0) slot.dirty = TRUE;
}

void W3DGrassBuffer::takeBreezeForDraw(void)
{
	Bool pause = TheScriptEngine && (TheScriptEngine->isTimeFrozenScript() || TheScriptEngine->isTimeFrozenDebug());
	if (TheGameLogic && TheGameLogic->isGamePaused()) {
		pause = TRUE;
	}
	if (TheScriptEngine) {
		m_breezeForDraw = weatherBreezeInfo();
	}
	m_pauseForDraw = pause;
	// the sway's phase walks here, once a client frame like the trees' (W3DTreeBuffer::drawTrees),
	// before the sun's map and the screen both draw: the two take the same bend
	const UnsignedInt now = TheGameClient ? TheGameClient->getFrame() : 0;
	if (!pause && now != m_lastPhaseFrame) {
		m_lastPhaseFrame = now;
		const BreezeInfo &info = m_breezeForDraw;
		const Real period = info.m_breezePeriod > 0 ? info.m_breezePeriod * SWAY_PERIOD_SHARE : (Real)LOGICFRAMES_PER_SECOND;
		m_phase += 2.0f * PI / period;
		if (m_phase > 2.0f * PI) {
			m_phase -= 2.0f * PI;
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** The shader (Trees.vso, under its own name for Direct3D 11) and the atlas. */
//-------------------------------------------------------------------------------------------------
static TextureClass *uploadCutout(std::vector<unsigned> &pixels, Int side, bool premultiplied)
{
	TextureClass *texture = MSGNEW("TextureClass") TextureClass(side,side,WW3D_FORMAT_A8R8G8B8,MIP_LEVELS_5);
	texture->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
	texture->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
	texture->Get_Filter().Set_Mip_Mapping(TextureFilterClass::FILTER_TYPE_BEST);
	// Tufts use premultiplied colours for filtering. The single leaf
	// contains valid colour beyond its outline and is already straight alpha.
	for (int level=0,w=side; level<5; ++level,w/=2) {
		SurfaceClass *surface = texture->Get_Surface_Level(level);
		Int pitch;
		auto *data = surface ? (UnsignedByte *)surface->Lock(&pitch) : NULL;
		if (!data) {
			REF_PTR_RELEASE(surface);
			REF_PTR_RELEASE(texture);
			return NULL;
		}
		for (int y=0; y<w; ++y) {
			auto *row = (unsigned *)(data+y*pitch);
			for (int x=0; x<w; ++x) {
				const unsigned p = pixels[y*w+x], alpha = p>>24;
				auto channel = [&](int shift) { return ((p>>shift)&255u)*255u/alpha; };
				row[x] = !premultiplied ? p : alpha ? (alpha<<24)|(channel(16)<<16)|(channel(8)<<8)|channel(0) : 0;
			}
		}
		surface->Unlock();
		REF_PTR_RELEASE(surface);
		if (level==4) break;
		for (int y=0; y<w; y+=2) for (int x=0; x<w; x+=2) {
			const unsigned *p = &pixels[y*w+x];
			unsigned avg = 0;
			for (int shift=0; shift<=24; shift+=8) {
				auto channel = [shift](unsigned c) { return (c>>shift)&255u; };
				const unsigned sum = channel(p[0])+channel(p[1])+channel(p[w])+channel(p[w+1]);
				avg |= ((sum+2)/4)<<shift;
			}
			pixels[(y/2)*(w/2)+x/2] = avg;
		}
	}
	return texture;
}


// The preview stores one texture slice per tuft. The game uses a single
// atlas and its existing modulate / alpha-test path on both backends.
static TextureClass *makeTuftAtlas()
{
	using namespace GrassArt::Tufts;
	constexpr Int side = variants * size;
	static_assert(layers <= variants*variants);
	std::vector<unsigned> pixels(side * side);
	for (int layer=WOODLAND*variants; layer<layers; ++layer) {
		const auto tile = bake(layer);
		const int start = (layer/variants*side + layer%variants)*size;
		for (int y=0; y<size; ++y)
			memcpy(&pixels[start + y*side], &tile[y*size], size*sizeof(unsigned));
	}
	return uploadCutout(pixels,side,true);
}

static TextureClass *makeShrubLeaf()
{
	constexpr Int side = 256;
	std::vector<unsigned> pixels(side*side);
	ShrubArt::bakeLeaf(pixels.data(),side);
	return uploadCutout(pixels,side,false);
}

Bool W3DGrassBuffer::makeDeviceObjects(Bool foliage, Bool blades)
{
	if (m_deviceFailed) return FALSE;
	if (blades && m_white == NULL) {
		// Vertex colours carry the local grass colour. Keep the same wind and shroud shader.
		m_white = MSGNEW("TextureClass") TextureClass(1, 1, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1);
		SurfaceClass *surface = m_white->Get_Surface_Level();
		if (surface) {
			surface->DrawPixel(0, 0, 0xffffffff);
			REF_PTR_RELEASE(surface);
			m_tufts = makeTuftAtlas();
			if (!m_tufts) DEBUG_LOG(("GROUNDFOLIAGE tuft atlas unavailable, retaining ground cover\n"));
		} else {
			REF_PTR_RELEASE(m_white);
		}
	}
	if (foliage && !m_textureMissing && m_texture == NULL) {
		if (TheFileSystem == NULL || !TheFileSystem->doesFileExist(GRASS_TEXTURE_PATH)) {
			DEBUG_LOG(("GROUNDFOLIAGE %s is missing, skipping atlas pieces\n", GRASS_TEXTURE_PATH));
		} else {
			m_texture = WW3DAssetManager::Get_Instance()->Get_Texture(GRASS_TEXTURE);
		}
		m_textureMissing = m_texture == NULL;
	}
	if (foliage && m_texture && !m_shrubLeaf) m_shrubLeaf = makeShrubLeaf();
	if ((!foliage || !m_texture) && (!blades || !m_white || !m_tufts)) return FALSE;
	if (m_vertexShader == NULL) {
		// DX8_FVF_XYZNDUV1, the tree buffer's layout: the normal carries the sway type, the colour
		// factor and the root's height (W3DTreeBuffer::allocateTreeBuffers)
		RenderUInt32 declaration[] =
		{
			D3DVSD_STREAM( 0 ),
			D3DVSD_REG( 0, D3DVSDT_FLOAT3 ),  // Position
			D3DVSD_REG( 1, D3DVSDT_FLOAT3 ),  // Normal
			D3DVSD_REG( 2, D3DVSDT_D3DCOLOR), // Diffuse color
			D3DVSD_REG( 7, D3DVSDT_FLOAT2 ),  // Tex coord
			D3DVSD_END()
		};
		RenderResult hr = W3DShaderManager::LoadAndCreateD3DVertexShader("shaders\\Trees.vso", &declaration[0],
			&m_vertexShader, &m_vertexDeclaration);
		if (Render_Failed(hr) || m_vertexShader == NULL) {
			DEBUG_LOG(("GROUNDFOLIAGE no vertex shader, no grass\n"));
			m_deviceFailed = TRUE;
			return FALSE;
		}
		// The loader registered this object as Trees.vso; a second registration overwrites it, so
		// Direct3D 11 draws it with the grass program (field projection, shadow receiving) and the
		// trees keep theirs.
		Direct3D11_Register_Engine_Shader(m_vertexShader, GRASS_SHADER_NAME);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Rooted cards: planes crossed about (x, y), each foot sunk under the drawn ground at its own corner
	and still, the top swaying.  A tuft is two planes, a shrub three.  upFromEachFoot stands each edge
	height over its own foot instead of the middle's, for a cliff's scatter: on a shelf or moderate rock a
	flat top left the uphill side a sliver, or put its foot over its top, and at the rim a foot past the
	edge hung that side down the drop. */
//-------------------------------------------------------------------------------------------------
Bool W3DGrassBuffer::addCards(Real x, Real y, Real yaw, Int planes, Real height, Real halfWidth, Real sink,
	Int atlasCell, Bool mirror, Real sway, UnsignedInt top, UnsignedInt root, Bool upFromEachFoot)
{
	const size_t base = m_vertices.size();
	if (base + planes * 4 > MAX_CHUNK_VERTICES || m_indices.size() + planes * 6 > MAX_CHUNK_INDICES) {
		return FALSE;
	}
	Real u0, v0, u1, v1;
	atlasCorners(atlasCell, u0, v0, u1, v1);
	v1 = v0 + (v1 - v0) * (ATLAS_ROOT_ROW / 256.0f);	// the painted roots, not the cell's bottom
	if (mirror) {
		const Real swap = u0; u0 = u1; u1 = swap;
	}
	const Real rootZ = m_terrain->getDrawnHeight(x, y) - sink;
	for (Int p = 0; p < planes; p++) {
		const Real angle = yaw + p * (PI / planes);
		const Real ax = WWMath::Cos(angle) * halfWidth, ay = WWMath::Sin(angle) * halfWidth;
		const Real z0 = m_terrain->getDrawnHeight(x - ax, y - ay) - sink;
		const Real z1 = m_terrain->getDrawnHeight(x + ax, y + ay) - sink;
		VertexFormatXYZNDUV1 v[4];
		putVertex(v[0], x - ax, y - ay, z0, sway, z0, root, u0, v1);
		putVertex(v[1], x + ax, y + ay, z1, sway, z1, root, u1, v1);
		const Real base1 = upFromEachFoot ? z1 : rootZ, base0 = upFromEachFoot ? z0 : rootZ;
		putVertex(v[2], x + ax, y + ay, base1 + height, sway, base1, top, u1, v0);
		putVertex(v[3], x - ax, y - ay, base0 + height, sway, base0, top, u0, v0);
		const UnsignedShort first = (UnsignedShort)m_vertices.size();
		m_vertices.insert(m_vertices.end(), v, v + 4);
		const UnsignedShort quad[6] = { first, (UnsignedShort)(first + 1), (UnsignedShort)(first + 2),
			first, (UnsignedShort)(first + 2), (UnsignedShort)(first + 3) };
		m_indices.insert(m_indices.end(), quad, quad + 6);
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
// Shoots use the foliage atlas. Their folded leaf pairs get an independent
// cutout and are appended only after all permanent geometry fits in the slot.
Bool W3DGrassBuffer::addBush(const ShrubSite &site, Bool arid, UnsignedInt light, Bool lush, Bool barren)
{
	using namespace ShrubArt;
	if (m_vertices.size()+maxShoots*bodyVertices > MAX_CHUNK_VERTICES ||
		m_indices.size()+maxShoots*bodyIndices > MAX_CHUNK_INDICES) return FALSE;

	struct Sink {
		std::vector<VertexFormatXYZNDUV1> &vertices;
		std::vector<UnsignedShort> &indices;
		Real sway;
		UnsignedInt light;
		bool detail;

		void point(GrassArt::Vec p, int tile, float u, float v, GrassArt::Vec colour, float bend, float)
		{
			if (!detail) {
				// Stem vertices only need an opaque sample. Their colour comes from the bark.
				if (tile == leafTile) tile = ATLAS_DEAD_BARK;
				Real u0,v0,u1,v1;
				atlasCorners(tile,u0,v0,u1,v1);
				u = u0+(u1-u0)*u;
				v = v0+(v1-v0)*v;
			}
			const auto rgb = tinted(light,Vector3(colour.x,colour.y,colour.z));
			vertices.emplace_back();
			putVertex(vertices.back(),p.x,p.y,p.z,sway,p.z-bend,rgb,u,v);
		}
		void quad(unsigned a,unsigned b,unsigned c,unsigned d)
		{
			for (unsigned index : {a,b,c,a,c,d}) indices.push_back(UnsignedShort(index));
		}
	};
	const Real sway = (Real)swayType(site.wx,site.wy,m_swayDirX,m_swayDirY,GUST_WAVE);
	Sink body{m_vertices,m_indices,sway,light,false};
	Sink leaves{m_leafVertices,m_indices,sway,light,true};
	grow(body,leaves,m_leafStarts,site,GrassArt::Vec{site.wx,site.wy,0},arid,
		[this](float x,float y) { return m_terrain->getDrawnHeight(x,y); },lush,barren);
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** A bush without 3D Grass: one of the dome variants, its canopy painting laid over it from straight
	above so the camera reads a round leafy blob, smooth shaded from the dome's own normals with a dark
	side and a darker ring where it meets the ground, the crown swaying.  The ring sits at its own
	drawn height, a little under it. */
//-------------------------------------------------------------------------------------------------
Bool W3DGrassBuffer::addDome(Real x, Real y, Real yaw, Real radius, Real height, Int variant, Int atlasCell,
	Real sway, const Vector3 &tint)
{
	if (m_vertices.size() + BUSH_CORNERS > MAX_CHUNK_VERTICES || m_indices.size() + BUSH_FACES * 3 > MAX_CHUNK_INDICES) {
		return FALSE;
	}
	Real u0, v0, u1, v1;
	atlasCorners(atlasCell, u0, v0, u1, v1);
	const Real c = WWMath::Cos(yaw), s = WWMath::Sin(yaw);
	const Real rootZ = m_terrain->getDrawnHeight(x, y) - BUSH_SINK;
	const Real (*corners)[3] = m_bushCorners[variant % BUSH_VARIANTS];
	// the ring sits on the ground at each corner; the fold at the ring's edge takes the crown under
	// the lowest of them, so on a slope it sinks into the ground rather than flattening to a disc
	// over the downhill side
	Real ringZ[BUSH_RING];
	Real lowest = rootZ;
	for (Int i = 0; i < BUSH_RING; i++) {
		ringZ[i] = m_terrain->getDrawnHeight(x + (corners[i][0] * c - corners[i][1] * s) * radius,
			y + (corners[i][0] * s + corners[i][1] * c) * radius) - BUSH_SINK;
		if (ringZ[i] < lowest) {
			lowest = ringZ[i];
		}
	}
	const Real crownFold = lowest - radius * 0.2f;
	const UnsignedShort first = (UnsignedShort)m_vertices.size();
	for (Int i = 0; i < BUSH_CORNERS; i++) {
		const Real lx = corners[i][0], ly = corners[i][1], lz = corners[i][2];
		const Real px = x + (lx * c - ly * s) * radius, py = y + (lx * s + ly * c) * radius;
		const Bool ring = i < BUSH_RING;
		const Real pz = ring ? ringZ[i] : rootZ + lz * height;
		// the dome's normal: the corner's direction, its height stretched back to the dome's shape
		Vector3 normal((lx * c - ly * s) * height, (lx * s + ly * c) * height, (ring ? 0.25f : lz) * radius);
		normal.Normalize();
		const UnsignedInt colour = lightRock(normal, tint, ring ? BUSH_CONTACT : 1.0f, BUSH_DARK);
		VertexFormatXYZNDUV1 v;
		putVertex(v, px, py, pz, sway, ring ? pz : crownFold, colour,
			u0 + (u1 - u0) * WWMath::Clamp(0.5f + lx / BUSH_UV_SPAN, 0.0f, 1.0f),
			v0 + (v1 - v0) * WWMath::Clamp(0.5f + ly / BUSH_UV_SPAN, 0.0f, 1.0f));
		m_vertices.push_back(v);
	}
	const int (*faces)[3] = bushFaces();
	for (Int f = 0; f < BUSH_FACES; f++) {
		for (Int e = 0; e < 3; e++) {
			m_indices.push_back((UnsignedShort)(first + faces[f][e]));
		}
	}
	return TRUE;
}

void W3DGrassBuffer::appendShrubLeaves(Slot &slot)
{
	// Each prefix is scattered over every bush in the chunk. If a grove is
	// exceptionally dense, spend the remaining 16-bit buffer space on leaves.
	for (unsigned first : m_leafStarts) {
		if (m_vertices.size()+ShrubArt::leafVertices > MAX_CHUNK_VERTICES ||
			m_indices.size()+ShrubArt::leafIndices > MAX_CHUNK_INDICES) break;
		const unsigned base = unsigned(m_vertices.size());
		const auto begin = m_leafVertices.begin()+first;
		m_vertices.insert(m_vertices.end(),begin,begin+ShrubArt::leafVertices);
		for (unsigned i : {0,1,4,0,4,3,1,2,5,1,5,4}) m_indices.push_back(UnsignedShort(base+i));
		++slot.leafCount;
	}
}

//-------------------------------------------------------------------------------------------------
/** One of our own trees (a dead one, a snowy fir), turned, scaled to height and stood on the drawn
	ground TREE_SINK into it, lit from its own normals. */
//-------------------------------------------------------------------------------------------------
Bool W3DGrassBuffer::addTreeMesh(const TreeMesh &mesh, Real x, Real y, Real yaw, Real height, const Vector3 &tint,
	const Vector3 &woodTint, Real dark)
{
	if (m_vertices.size() + mesh.vertices.size() > MAX_CHUNK_VERTICES
		|| m_indices.size() + mesh.indices.size() > MAX_CHUNK_INDICES) {
		return FALSE;
	}
	const Real c = WWMath::Cos(yaw), s = WWMath::Sin(yaw);
	const Real rootZ = m_terrain->getDrawnHeight(x, y) - TREE_SINK;
	const TreeShade canopy(x, y, false, m_treeLighting);
	const UnsignedShort first = (UnsignedShort)m_vertices.size();
	for (size_t i = 0; i < mesh.vertices.size(); i++) {
		const TreeVertex &t = mesh.vertices[i];
		Real u0, v0, u1, v1;
		atlasCorners(t.cell, u0, v0, u1, v1);
		Vector3 normal(t.nx * c - t.ny * s, t.nx * s + t.ny * c, t.nz);
		Real exposure;
		UnsignedInt colour = lightRock(normal, t.cell == ATLAS_DEAD_BARK ? woodTint : tint, 1.0f, dark, &exposure);
		if (m_treeLighting) colour = canopy.colour(colour, t.z, exposure);
		if (m_leafLighting && (t.cell == ATLAS_FIR_WHORL || t.cell == ATLAS_FIR_SPIRE))
			colour = Leaves::weights(colour,t.z,sqrtf(t.x*t.x+t.y*t.y)*height,exposure,true);
		VertexFormatXYZNDUV1 v;
		// Hold the heavy branches still. The outer needles have their own light motion.
		const Real pz = rootZ + t.z * height;
		putVertex(v, x + (t.x * c - t.y * s) * height, y + (t.x * s + t.y * c) * height, pz, 0.0f, pz,
			colour, u0 + (u1 - u0) * t.u, v0 + (v1 - v0) * t.v);
		m_vertices.push_back(v);
	}
	for (size_t i = 0; i < mesh.indices.size(); i++) {
		m_indices.push_back((UnsignedShort)(first + mesh.indices[i]));
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** A card lying on the ground, FLAT_GRID vertices a side so it bends with the subdivided ground's
	five unit triangles, FLAT_LIFT above it. */
//-------------------------------------------------------------------------------------------------
Bool W3DGrassBuffer::addFlat(Real x, Real y, Real yaw, Real half, Int atlasCell, UnsignedInt colour)
{
	const Int n = FLAT_GRID, cells = FLAT_GRID - 1;
	if (m_vertices.size() + n * n > MAX_CHUNK_VERTICES || m_indices.size() + cells * cells * 6 > MAX_CHUNK_INDICES) {
		return FALSE;
	}
	Real u0, v0, u1, v1;
	atlasCorners(atlasCell, u0, v0, u1, v1);
	const Real c = WWMath::Cos(yaw) * half, s = WWMath::Sin(yaw) * half;
	const UnsignedShort first = (UnsignedShort)m_vertices.size();
	for (Int j = 0; j < n; j++) {
		for (Int i = 0; i < n; i++) {
			const Real fi = (Real)i / cells, fj = (Real)j / cells;
			const Real a = fi * 2.0f - 1.0f, b = fj * 2.0f - 1.0f;
			const Real px = x + a * c - b * s, py = y + a * s + b * c;
			const Real pz = m_terrain->getDrawnHeight(px, py) + FLAT_LIFT;
			VertexFormatXYZNDUV1 v;
			putVertex(v, px, py, pz, 0.0f, pz, colour, u0 + (u1 - u0) * fi, v0 + (v1 - v0) * fj);
			m_vertices.push_back(v);
		}
	}
	for (Int j = 0; j < cells; j++) {
		for (Int i = 0; i < cells; i++) {
			const UnsignedShort a = (UnsignedShort)(first + j * n + i);
			const UnsignedShort quad[6] = { a, (UnsignedShort)(a + 1), (UnsignedShort)(a + n + 1),
				a, (UnsignedShort)(a + n + 1), (UnsignedShort)(a + n) };
			m_indices.insert(m_indices.end(), quad, quad + 6);
		}
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** A rock: one of the icosahedron variants, faceted (a boulder's faces split in four, so up close it
	is no crude prism), its texture projected along each face's main axis.  Lit from its own normals
	with a dark side, darker still where it meets the ground, and tinted the ground's colour.  It sits
	sink radii under the lowest ground beneath it, so a slope never shows its underside. */
//-------------------------------------------------------------------------------------------------
Bool W3DGrassBuffer::addRock(Real x, Real y, Real yaw, Real radius, Real stretch, Int variant, Int atlasCell,
	Bool detailed, Real sink, const Vector3 &tint)
{
	const Int triangles = detailed ? ROCK_FACES * 4 : ROCK_FACES;
	if (m_vertices.size() + triangles * 3 > MAX_CHUNK_VERTICES || m_indices.size() + triangles * 3 > MAX_CHUNK_INDICES) {
		return FALSE;
	}
	Real u0, v0, u1, v1;
	atlasCorners(atlasCell, u0, v0, u1, v1);
	const Real c = WWMath::Cos(yaw), s = WWMath::Sin(yaw);
	// the lowest drawn ground under the whole footprint, out to the stretched side's reach in eight
	// directions, so the downhill side of a rock on a slope is buried rather than hanging in the air
	const Real middle = m_terrain->getDrawnHeight(x, y);
	Real ground = middle;
	const Real reach = radius * stretch * ROCK_MAX_RADIUS * 1.05f;	// the widest corner, or a split edge pushed out
	for (Int k = 0; k < 8; k++) {
		const Real a = k * (PI * 0.25f);
		const Real below = m_terrain->getDrawnHeight(x + WWMath::Cos(a) * reach, y + WWMath::Sin(a) * reach);
		if (below < ground) {
			ground = below;
		}
	}
	// but not down a drop the rock's edge reaches over: it would vanish into the ground at its middle
	if (ground < middle - ROCK_DROP * radius) {
		ground = middle - ROCK_DROP * radius;
	}
	const Real centreZ = ground - sink * radius;
	const Int v = variant % ROCK_VARIANTS;
	const Real (*corners)[3] = m_rockCorners[v];
	const int (*faces)[3] = rockFaces();
	for (Int f = 0; f < ROCK_FACES; f++) {
		// the face, or its four quarters split at the edges' pushed-out middles
		Real tri[4][3][3];
		Int count = 1;
		const Int ia = faces[f][0], ib = faces[f][1], ic = faces[f][2];
		if (!detailed) {
			memcpy(tri[0][0], corners[ia], sizeof(tri[0][0]));
			memcpy(tri[0][1], corners[ib], sizeof(tri[0][1]));
			memcpy(tri[0][2], corners[ic], sizeof(tri[0][2]));
		} else {
			Real ab[3], bc[3], ca[3];
			rockMidpoint(v, ia, ib, corners, ab);
			rockMidpoint(v, ib, ic, corners, bc);
			rockMidpoint(v, ic, ia, corners, ca);
			const Real *quarters[4][3] = {
				{ corners[ia], ab, ca }, { ab, corners[ib], bc }, { ca, bc, corners[ic] }, { ab, bc, ca } };
			for (Int q = 0; q < 4; q++) {
				for (Int e = 0; e < 3; e++) {
					memcpy(tri[q][e], quarters[q][e], sizeof(tri[q][e]));
				}
			}
			count = 4;
		}
		for (Int q = 0; q < count; q++) {
			Vector3 local[3], world[3];
			for (Int e = 0; e < 3; e++) {
				local[e].Set(tri[q][e][0] * stretch, tri[q][e][1], tri[q][e][2]);
				world[e].Set(x + (local[e].X * c - local[e].Y * s) * radius, y + (local[e].X * s + local[e].Y * c) * radius,
					centreZ + local[e].Z * radius);
			}
			Vector3 normal;
			Vector3::Cross_Product(world[1] - world[0], world[2] - world[0], &normal);
			normal.Normalize();
			const Vector3 outward = (world[0] + world[1] + world[2]) * (1.0f / 3.0f) - Vector3(x, y, centreZ);
			if (Vector3::Dot_Product(normal, outward) < 0.0f) {
				normal = normal * -1.0f;
			}
			Vector3 localNormal;
			Vector3::Cross_Product(local[1] - local[0], local[2] - local[0], &localNormal);
			const Real nx = fabsf(localNormal.X), ny = fabsf(localNormal.Y), nz = fabsf(localNormal.Z);
			const UnsignedInt lit = lightRock(normal, tint, 1.0f);
			const UnsignedInt contact = lightRock(normal, tint, ROCK_CONTACT);
			for (Int e = 0; e < 3; e++) {
				Real a, b;
				if (nz >= nx && nz >= ny) {
					a = local[e].X; b = local[e].Y;
				} else if (nx >= ny) {
					a = local[e].Y; b = local[e].Z;
				} else {
					a = local[e].X; b = local[e].Z;
				}
				const Real tu = WWMath::Clamp(0.5f + a / 3.6f, 0.0f, 1.0f), tv = WWMath::Clamp(0.5f + b / 3.6f, 0.0f, 1.0f);
				VertexFormatXYZNDUV1 vertex;
				// the ring where it meets the ground darker, the contact shadow a rock casts on itself
				const Bool atGround = world[e].Z < ground + 0.15f * radius;
				putVertex(vertex, world[e].X, world[e].Y, world[e].Z, 0.0f, world[e].Z, atGround ? contact : lit,
					u0 + (u1 - u0) * tu, v0 + (v1 - v0) * tv);
				m_indices.push_back((UnsignedShort)m_vertices.size());
				m_vertices.push_back(vertex);
			}
		}
	}
	return TRUE;
}

namespace
{
	Real smoothGrass(Real x)
	{
		x = WWMath::Clamp(x, 0.0f, 1.0f);
		return x*x*(3 - 2*x);
	}

	Real grassPatch(Real x, Real y, Int salt)
	{
		const Int i = (Int)floorf(x), j = (Int)floorf(y);
		const Real u = smoothGrass(x-i), v = smoothGrass(y-j);
		return (unit(hash(i,j,salt))*(1-u) + unit(hash(i+1,j,salt))*u)*(1-v)
			+ (unit(hash(i,j+1,salt))*(1-u) + unit(hash(i+1,j+1,salt))*u)*v;
	}
}

// What a patch takes from the map, on the drawing thread: getExtraAlphaUVData keeps its answers.
void W3DGrassBuffer::readBlades(BladeBake &bake, Slot &slot, Int key, Bool field)
{
	const Int span = field ? GrassDetail::PATCH_CELLS : BLADE_CELLS;
	slot.contactCells = 0;
	slot.key = key;
	slot.dirty = FALSE;
	slot.ends.clear();
	const Int across = (m_width + span - 1) / span;
	const Int x0 = key % across * span, y0 = key / across * span;
	bake.slot = &slot;
	bake.field = field;
	bake.packsRoots = Direct3D11_Present_Is_Enabled();
	bake.share = field ? 1.0f : GrassDetail::uploaded(m_blades);
	bake.x0 = x0;
	bake.y0 = y0;
	const Coord3D &ray = TheGlobalData->m_terrainLightPos[0];
	bake.sun.Set(ray.x,ray.y,ray.z);
	if (bake.sun.Length2() > .000001f) bake.sun.Normalize();
	else bake.sun.Set(0,0,-1);
	WorldHeightMap *map = m_terrain->getMap();
	bake.cells.clear();
	for (Int y = y0; y < min(y0 + span, m_height - 1); ++y) {
		for (Int x = x0; x < min(x0 + span, m_width - 1); ++x) {
			const Int ndx = y * m_width + x;
			const UnsignedByte *cell = &m_cells[(size_t)ndx * CELL_BYTES];
			if (!cell[BYTE_BLADES]) continue;
			bake.cells.emplace_back();
			GrassCell &c = bake.cells.back();
			c.x = x;
			c.y = y;
			c.planted = FALSE;
			c.light = lightOn(cellNormal(map, x, y, NORMAL_TO_UP), 1.0f);
			c.canopy = cell[BYTE_CANOPY] >= 3 ? 0.4f : cell[BYTE_CANOPY] == 2 ? 0.7f : 1.0f;
			c.bushRadius = 0;
			if (m_bladesWithProps && pieceHere(x, y, PIECE_SHRUB, cell)) {
				const ShrubSite site(x-m_border,y-m_border,cell);
				c.bushU = site.tuft.fx;
				c.bushV = site.tuft.fy;
				c.bushRadius = site.radius() * (m_lush ? ShrubArt::lushSize : 1.0f) / MAP_XY_FACTOR;
			}
			for (Int layer = 0; layer < 3; ++layer) {
				GrassPaint &paint = c.paint[layer];
				Int tile = map->m_tileNdxes[ndx];
				if (layer) {
					const Short *table = layer == 1 ? map->m_blendTileNdxes : map->m_extraBlendTileNdxes;
					const Int blend = table ? table[ndx] : 0;
					if (blend <= 0 || blend >= map->m_numBlendedTiles || blend >= NUM_BLEND_TILES) continue;
					tile = map->m_blendedTiles[blend].blendNdx;
					Real U[4], V[4];
					Bool cliff;
					if (layer == 1)
						map->getAlphaUVData(x - map->getDrawOrgX(), y - map->getDrawOrgY(), U, V, paint.alpha, &paint.flip, FALSE);
					else
						map->getExtraAlphaUVData(x, y, U, V, paint.alpha, &paint.flip, &cliff);
				}
				if (tile < 0 || tile / 4 >= NUM_SOURCE_TILES) continue;
				TileData *source = map->getSourceTile(tile / 4);
				if (!source) continue;
				paint.style = m_bladeStyles[tile / 4];
				paint.rgb = source->getRGBDataForWidth(16) + 4 * (8 * (tile & 1) + 16 * 8 * ((tile & 2) >> 1));
			}
		}
	}
}

// Bake in rounds, one clump per cell per round. A prefix of the buffer is an evenly spaced
// subset at every distance. No sorting, per-frame sampling, or individual shadow casters.
// Runs beside other patches: it writes its own bake and only reads the terrain and this buffer.
void W3DGrassBuffer::growBlades(BladeBake &bake) const
{
	// One quad per persistent tuft. The denser mesh checks the space
	// available to each complete round including the contact overlay.
	static_assert(GrassDetail::PATCH_CELLS * GrassDetail::PATCH_CELLS * GrassDetail::ROUNDS * 6 <= 65535 - BUFFER_STEP,
		"field buffer overflow");
	const Bool field = bake.field;
	const Int x0 = bake.x0, y0 = bake.y0;
	const Real originX = (x0 - m_border)*MAP_XY_FACTOR, originY = (y0 - m_border)*MAP_XY_FACTOR;
	const Vector3 &sun = bake.sun;
	BladeShade &shade = bake.shade;
	shade = BladeShade(MAP_XY_FACTOR, sun.X, sun.Y);
	GrassArt::Mesh &clump = bake.clump;
	std::vector<VertexFormatXYZNDUV1> &vertices = bake.vertices;
	std::vector<UnsignedShort> &indices = bake.indices;
	vertices.clear();
	indices.clear();
	bake.ends.clear();
	bake.contactCells = 0;
	GrassCell *cells = bake.cells.data();
	const Int count = (Int)bake.cells.size();
	const Int rounds = field ? GrassDetail::ROUNDS : GrassDetail::DENSE_ROUNDS;
	const Int reserved = field ? 0 : count*24;
	const Int maxIndices = 65535 - BUFFER_STEP - reserved;
	for (Int round = 0; round < rounds; ++round) {
		// A flower is the most expensive clump (five blades, two stem
		// triangles and fifteen petal triangles). Stop at a complete round
		// so a 16-bit buffer boundary never cuts a row through the patch.
		if (!field && (Int)indices.size() + count*66 > maxIndices) break;
		for (Int i = 0; i < count; ++i) {
			GrassCell &c = cells[i];
			const GrassDetail::Site site(c.x,c.y,round,!field);
			const int sx=site.x, sy=site.y;
			auto random = [&](Int salt) { return unit(hash(sx, sy, salt)); };
			const Real u = site.u, v = site.v;
			const GrassPaint *p = c.paint;
			const BladeBlend blend(bladeAlpha(p[1].alpha, p[1].flip, u, v), bladeAlpha(p[2].alpha, p[2].flip, u, v));
			BladeStyle kind = p[blend.pick(random(115))].style;
			if (!kind) continue;
			const Real x = (c.x - m_border + u) * MAP_XY_FACTOR, y = (c.y - m_border + v) * MAP_XY_FACTOR;
			// Ultra's green grass flowers in drifts
			if (m_lush && kind != DRY_GRASS && grassPatch(x/45, y/45, 106) > LUSH_MEADOW_FLOWERS) kind = FLOWERS;
			const auto &shape = GrassArt::styles[kind];
			const Real patch = grassPatch(x/14, y/14, 92);
			Real density = shape.density * c.canopy;
			if (kind == DRY_GRASS || kind == WOODLAND) density *= .50f + .80f * smoothGrass((patch-.2f)*1.8f);
			if (m_lush) density *= LUSH_GRASS_DENSITY;
			if (random(33) >= density) continue;

			Real edge = smoothGrass(blend.cover(p[0].style, p[1].style, p[2].style) * 1.65f);
			if (c.bushRadius > 0) {
				const Real du = u - c.bushU, dv = v - c.bushV;
				edge *= smoothGrass((sqrtf(du*du + dv*dv)/c.bushRadius - .55f) * 1.6f);
			}
			if (edge < .08f) continue;
			const Real height = (kind == TURF ? 2.3f + 1.4f*patch : 1.1f + 1.8f*patch)
				* shape.height * (.76f + .48f*random(34)) * edge * (m_lush ? LUSH_GRASS_HEIGHT : 1.0f);
			// The shader uses the fractional part to damp the sway of shorter, stiffer blades.
			const Real sway = (Real)swayType(x, y, m_swayDirX, m_swayDirY, GUST_WAVE)
				+ (kind == TURF || kind == WOODLAND ? .09f : kind == DRY_GRASS ? .05f : 0.0f);
			const Vector3 local = p[0].colour(u,v)*blend.base + p[1].colour(u,v)*blend.overlay + p[2].colour(u,v)*blend.extra;
			const Real dry = smoothGrass((grassPatch(x/32, y/32, 43)-.37f)*2.7f);
			const GrassArt::Vec root = shape.root*.35f + GrassArt::Vec{local.X,local.Y,local.Z}*.34f;
			const GrassArt::Vec tip = (shape.tip*.48f + GrassArt::Vec{local.X,local.Y,local.Z}*.75f)*(.96f+.08f*dry);
			const Real flowers = kind == FLOWERS ? smoothGrass((grassPatch(x/8,y/8,105)-.42f)*3.8f) : 0.f;
			const UnsignedShort first = (UnsignedShort)vertices.size();
			if (field) {
				// One wind-animated, terrain-rooted quad per site. Stagger its
				// direction in world space so the field never forms camera rows.
				using namespace GrassArt::Tufts;
				Int variant = hash(sx,sy,162)%variants;
				if (kind == FLOWERS) variant = variant%(variants/2) + (random(163)<flowers ? variants/2 : 0);
				const Real half = width*(.36f+.26f*random(164))*sqrtf(edge)*(kind==TURF ? .8f : 1.f);
				const Real angle = 2*PI*random(165);
				const Real dx = half*WWMath::Cos(angle), dy = half*WWMath::Sin(angle);
				const Real top = height*scale(kind)*(kind==TURF ? 1.14f : 1.04f);
				const Vector3 gain(tip.x/shape.tip.x,tip.y/shape.tip.y,tip.z/shape.tip.z);
				// The terrain can be warmer or brighter than the baked grass.
				// Reserve a factor of two in the 8-bit colour for that gain.
				const UnsignedInt colour = tinted(c.light,gain*.5f);
				for (Int end = 0; end < 2; ++end) {
					const Real bx=x+(end ? dx : -dx), by=y+(end ? dy : -dy);
					const Real foot=m_terrain->getDrawnHeight(bx,by)-.12f;
					const Real tu=(variant+(end ? .94f : .06f))/variants;
					// The field has no per-root occlusion. Store both horizontal
					// offsets in its spare colour factor for the vertex shader.
					const Real offset = GrassArt::Tufts::packOffset(end ? dx : -dx, end ? dy : -dy);
					vertices.emplace_back();
					putVertex(vertices.back(),bx,by,foot,sway,foot,colour,tu,(kind+.06f)/variants);
					vertices.back().ny = offset;
					vertices.emplace_back();
					putVertex(vertices.back(),bx,by,foot+top,sway,foot,colour,tu,(kind+.94f)/variants);
					vertices.back().ny = offset;
				}
				for (Int k : {0,1,3,0,3,2}) indices.push_back(UnsignedShort(first+k));
			} else {
				c.planted = TRUE;
				shade.add(x-originX,y-originY,height);
				const Real z = m_terrain->getDrawnHeight(x,y)-.12f;
				clump.vertices.clear();
				clump.indices.clear();
				GrassArt::growClump(clump,kind,sx,sy,{x,y,z},height,root,tip,edge>.55f,flowers,
					{-sun.X,-sun.Y,-sun.Z});
				for (const auto &blade : clump.vertices) {
					const auto &light = blade.light;
					vertices.emplace_back();
					putVertex(vertices.back(),blade.p.x,blade.p.y,blade.p.z,sway,z,
						tinted(c.light,Vector3(light.x,light.y,light.z)),blade.u,blade.v);
					VertexFormatXYZNDUV1 &corner = vertices.back();
					if (bake.packsRoots && corner.z != corner.nz) {
						const Real FURTHEST = 3.9f;	// what packOffset holds
						corner.ny = GrassArt::Tufts::packOffset(WWMath::Clamp(corner.x-x, -FURTHEST, FURTHEST),
							WWMath::Clamp(corner.y-y, -FURTHEST, FURTHEST));
					}
				}
				for (unsigned k : clump.indices) indices.push_back(UnsignedShort(first+k));
			}
			bake.ends.push_back((UnsignedInt)indices.size() | ((UnsignedInt)vertices.size() << 16));
		}
	}
	bake.clumps = (Int)bake.ends.size();
	if (field || bake.clumps == 0) return;

	// All neighbours have contributed. The original colour multiplier darkens just
	// the roots, interpolating back to normal lighting on the way up the blade.
	for (VertexFormatXYZNDUV1 &v : vertices) {
		if (v.z == v.nz) v.ny = shade.rootLight(v.x-originX, v.y-originY);
	}
	// The exact same triangles as the subdivided ground, lifted just clear of it.
	// Append to this slot's buffers, outside every prefix used for blade thinning.
	for (Int i = 0; i < count; ++i) {
		const GrassCell &c = cells[i];
		if (!c.planted) continue;
		const Int first = (Int)vertices.size();
		for (Int b = 0; b < 3; ++b) for (Int a = 0; a < 3; ++a) {
			const Real dx = c.x-x0 + a*.5f, dy = c.y-y0 + b*.5f;
			const Real z = m_terrain->drawnHalfZ(2*c.x+a, 2*c.y+b) + .035f;
			vertices.emplace_back();
			putVertex(vertices.back(), originX + dx*MAP_XY_FACTOR, originY + dy*MAP_XY_FACTOR,
				z, 0, z, 0xffffffff, dx/BLADE_CELLS, dy/BLADE_CELLS);
		}
		const size_t at = indices.size();
		indices.resize(at + 24);
		TerrainSubdivide::cell(&indices[at], first, m_terrain->drawnFlip(c.x, c.y));
		++bake.contactCells;
	}

	// The upload costs more than the growing, and most of a patch is never drawn from afar. The
	// contact cells close up behind the clumps that go; the shade is that of the whole patch.
	const size_t kept = max((size_t)1, (size_t)ceilf(bake.share * bake.ends.size()));
	if (kept >= bake.ends.size()) return;
	const UnsignedInt whole = bake.ends.back(), end = bake.ends[kept - 1];
	const Int fewer = (whole >> 16) - (end >> 16);
	vertices.erase(vertices.begin() + (end >> 16), vertices.begin() + (whole >> 16));
	indices.erase(indices.begin() + (end & 0xffff), indices.begin() + (whole & 0xffff));
	for (size_t i = end & 0xffff; i < indices.size(); ++i) indices[i] = UnsignedShort(indices[i] - fewer);
	bake.ends.resize(kept);
}

void W3DGrassBuffer::uploadBlades(BladeBake &bake)
{
	Slot &slot = *bake.slot;
	slot.clumps = bake.clumps;
	if (bake.ends.empty()) return;
	slot.ends = bake.ends;
	// without its texture the overlay's cells lie past the last clump and nothing draws them
	if (!bake.field && uploadContacts(slot, bake.shade)) slot.contactCells = bake.contactCells;
	if (!uploadChunk(slot, bake.vertices, bake.indices)) releaseSlot(slot);
}

void W3DGrassBuffer::finishBakes(Int queued)
{
	JobSystem::parallel_for(queued, 1, [](Int index, void *context) {
		W3DGrassBuffer &buffer = *(W3DGrassBuffer *)context;
		buffer.growBlades(buffer.m_bakes[index]);
	}, this);
	for (Int i = 0; i < queued; ++i) uploadBlades(m_bakes[i]);
}

// One small clamped texture per cached chunk. Reuse it across rebakes and slot
// eviction. A missed texture upload leaves the blades usable without the overlay.
Bool W3DGrassBuffer::uploadContacts(Slot &slot, const BladeShade &shade)
{
	const Int size = BladeShade::SIZE;
	if (!slot.contact) {
		slot.contact = MSGNEW("TextureClass") TextureClass(size, size, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1);
		slot.contact->Get_Filter().Set_U_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
		slot.contact->Get_Filter().Set_V_Addr_Mode(TextureFilterClass::TEXTURE_ADDRESS_CLAMP);
	}
	SurfaceClass *surface = slot.contact->Get_Surface_Level();
	if (!surface) return FALSE;
	Int pitch;
	UnsignedByte *data = (UnsignedByte *)surface->Lock(&pitch);
	if (data) {
		for (Int y = 0; y < size; ++y) {
			UnsignedInt *row = (UnsignedInt *)(data + y*pitch);
			for (Int x = 0; x < size; ++x) {
				// At most 35% shade. Leave the destination alpha channel untouched.
				const UnsignedInt grey = (shade.pixels[y*size+x]*90u) >> 8;
				row[x] = grey * 0x010101u;
			}
		}
		surface->Unlock();
	}
	REF_PTR_RELEASE(surface);
	return data != NULL;
}

//-------------------------------------------------------------------------------------------------
/** Bake one chunk, its pieces in PieceGroup order and the cards of each group by rank, so drawing
	the first n of a group is an even thinning. */
//-------------------------------------------------------------------------------------------------
void W3DGrassBuffer::buildChunk(Slot &slot, Int key)
{
	slot.key = key;
	slot.dirty = FALSE;
	memset(slot.groups, 0, sizeof(slot.groups));
	slot.drawnThin = 0;
	slot.leafCount = slot.drawnLeaves = 0;
	m_leafStarts.clear();
	m_leafVertices.clear();
	slot.ends.clear();

	const Int cx = key % m_chunksX, cy = key / m_chunksX;
	const Int x0 = cx * m_chunkCells, y0 = cy * m_chunkCells;
	const Int x1 = min(x0 + m_chunkCells, m_width - 1), y1 = min(y0 + m_chunkCells, m_height - 1);
	m_scratch.clear();
	for (Int y = y0; y < y1; y++) {
		for (Int x = x0; x < x1; x++) {
			const UnsignedByte *cell = &m_cells[((size_t)y * m_width + x) * CELL_BYTES];
			ChunkPiece cp;
			cp.x = (Short)x;
			cp.y = (Short)y;
			for (Int k = 0; !m_replacedTufts && k < MAX_TUFTS_PER_CELL; k++) {
				if (tuftPresent(x, y, k, tuftDensity(cell))) {
					cp.rank = placeTuft(x, y, k).rank;
					cp.piece = PIECE_TUFT;
					cp.k = (UnsignedByte)k;
					cp.group = (UnsignedByte)pieceGroup(PIECE_TUFT);
					m_scratch.push_back(cp);
				}
			}
			for (Int p = PIECE_SHRUB; p < PIECE_KINDS; p++) {
				const Int offset = p == PIECE_SHRUB ? m_border : 0;
				if (pieceHere(x, y, (Piece)p, cell)) {
					cp.rank = placeTuft(x - offset, y - offset, pieceSlot((Piece)p)).rank;
					cp.piece = (UnsignedByte)p;
					cp.k = 0;
					cp.group = (UnsignedByte)pieceGroup((Piece)p);
					m_scratch.push_back(cp);
				}
			}
		}
	}
	if (m_scratch.empty()) {
		return;
	}
	// Big trees first, the remaining fixed pieces, then the
	// upright and the flat cards, each by rank
	std::sort(m_scratch.begin(), m_scratch.end(), [](const ChunkPiece &a, const ChunkPiece &b) {
		if (a.group != b.group) return a.group < b.group;
		if (a.rank != b.rank) return a.rank < b.rank;
		if (a.y != b.y) return a.y < b.y;
		if (a.x != b.x) return a.x < b.x;
		if (a.piece != b.piece) return a.piece < b.piece;
		return a.k < b.k;
	});

	WorldHeightMap *map = m_terrain->getMap();
	m_vertices.clear();
	m_indices.clear();
	// a leafed bush costs about 1100 indices, its leaves appended after every other piece: Ultra's own
	// bushes take what room High's leave, so the chunk's leaves still fit
	Int lushRoom = LUSH_CHUNK_BUSHES;
	if (m_lush) {
		for (const ChunkPiece &cp : m_scratch) {
			if (cp.piece == PIECE_SHRUB && piecePresent(cp.x-m_border, cp.y-m_border, PIECE_SHRUB,
				&m_cells[((size_t)cp.y * m_width + cp.x) * CELL_BYTES])) --lushRoom;
		}
	}
	Int lushBushes = 0;
	for (size_t n = 0; n < m_scratch.size(); n++) {
		const ChunkPiece &cp = m_scratch[n];
		const UnsignedByte *cell = &m_cells[((size_t)cp.y * m_width + cp.x) * CELL_BYTES];
		const Piece piece = (Piece)cp.piece;
		const Tuft t = piece == PIECE_TUFT ? placeCellTuft(cp.x, cp.y, cp.k, cell) : placeTuft(cp.x, cp.y, pieceSlot(piece));
		const Real wx = (cp.x - m_border + t.fx) * MAP_XY_FACTOR;
		const Real wy = (cp.y - m_border + t.fy) * MAP_XY_FACTOR;
		const Int rockAtlas = rockCell((Rock)(cell[BYTE_FLAGS] & CF_ROCK_MASK));
		const Int variant = (Int)(t.rank >> 24);
		Bool added = FALSE;
		switch (piece) {
		case PIECE_TUFT:
		case PIECE_FERN:
		case PIECE_SAPLING:
		case PIECE_STUMP: {
			const Vector3 normal = cellNormal(map, cp.x, cp.y, NORMAL_TO_UP);
			UnsignedInt top = lightOn(normal, 1.0f);
			UnsignedInt root = lightOn(normal, ROOT_SHADE);
			const Real sway = (Real)swayType(wx, wy, m_swayDirX, m_swayDirY, GUST_WAVE);
			if (piece == PIECE_TUFT) {
				const Real h = TUFT_HEIGHT * t.scale;
				RGBColor ground;
				map->getTerrainColorAt(wx, wy, &ground);
				const Int atlasCell = groundTuftCell(t.atlasCell, cp.x, cp.y, cp.k, REAL_TO_INT(ground.red * 255.0f),
					REAL_TO_INT(ground.green * 255.0f), REAL_TO_INT(ground.blue * 255.0f));
				added = addCards(wx, wy, t.yaw, 2, h, h * TUFT_HALF_WIDTH, TUFT_SINK, atlasCell, t.mirror, sway, top, root,
					scatterTier(cell) != SCATTER_NONE);
			} else if (piece == PIECE_STUMP) {
				const Real h = STUMP_HEIGHT * t.scale;
				added = addCards(wx, wy, t.yaw, 2, h, h * 0.6f, TUFT_SINK, ATLAS_STUMP, t.mirror, 0.0f, top, root);
			} else {
				// green things under trees take the grass's hue under them, as the bushes do
				const Vector3 tint = bushTint(map, wx, wy);
				top = tinted(top, tint);
				root = tinted(root, tint);
				const Bool fern = piece == PIECE_FERN;
				const Real h = (fern ? FERN_HEIGHT : SAPLING_HEIGHT) * t.scale;
				added = addCards(wx, wy, t.yaw, 2, h, h * (fern ? 0.6f : 0.4f), TUFT_SINK, fern ? ATLAS_FERN : ATLAS_SAPLING,
					t.mirror, sway, top, root);
			}
			break;
		}
		case PIECE_SHRUB: {
			if (!m_replacedTufts) {
				// without 3D Grass our domes and scrub cards: Generals Modernized's leafy shoots stand
				// knee high and dark, and from the default camera they sank into the grove floor
				RGBColor ground;
				map->getTerrainColorAt(wx, wy, &ground);
				const Int bush = groundShrubCell(shrubCell(cp.x, cp.y, cell), cp.x, cp.y, cell, REAL_TO_INT(ground.red * 255.0f),
					REAL_TO_INT(ground.green * 255.0f), REAL_TO_INT(ground.blue * 255.0f));
				const Real sway = (Real)swayType(wx, wy, m_swayDirX, m_swayDirY, GUST_WAVE);
				// each a little lighter or darker than the next, and 0.6 to 1.4 of its size
				const Real shade = 0.9f + 0.2f * unit(hash(cp.x, cp.y, SALT_KIND + 0x41));
				const Real size = 0.6f + 1.6f * (t.scale - 0.75f);
				if (shrubCards(bush)) {
					// dry scrub stays upright cards: as a dark dome on sand it read as a burnt hole.  A leafy bush
					// on green ground takes the grass's hue under its brightness: a dome there read as a lime ball
					const Vector3 normal = cellNormal(map, cp.x, cp.y, NORMAL_TO_UP);
					const Vector3 dim = bush == ATLAS_SHRUB_SCRUB ? Vector3(shade, shade, shade) : cardTint(map, wx, wy, bush) * shade;
					const Real h = SCRUB_HEIGHT * size;
					added = addCards(wx, wy, t.yaw, 3, h, h * SCRUB_HALF_WIDTH, SCRUB_SINK, bush, t.mirror, sway,
						tinted(lightOn(normal, 1.0f), dim), tinted(lightOn(normal, ROOT_SHADE), dim));
				} else {
					const Real radius = BUSH_RADIUS * size;
					added = addDome(wx, wy, t.yaw * 4.0f, radius, radius * BUSH_SQUASH, variant, bush, sway,
						bushTint(map, wx, wy) * shade);
				}
				break;
			}
			// Ultra's own bushes stop at lushRoom, and High's always stay
			if (m_lush && !piecePresent(cp.x-m_border, cp.y-m_border, PIECE_SHRUB, cell)
				&& ++lushBushes > lushRoom) continue;
			const ShrubSite site(cp.x-m_border,cp.y-m_border,cell);
			// classify keeps a flooded grassless cell's ground for High's pebbles: no scrub out of a lake
			if (m_lush && !cell[BYTE_GRASS] && TheTerrainLogic && TheTerrainLogic->isUnderwater(site.wx, site.wy)) continue;
			const Int tile = map->m_tileNdxes[cp.y*m_width+cp.x] >> 2;
			const Bool arid = scrubGround(cell) || dryGround(cell)
				|| (tile >= 0 && tile < Int(m_bladeStyles.size()) && m_bladeStyles[tile] == DRY_GRASS);
			// Ultra's scrub with no grass under it, its sand, dirt and snow brush among it, is all dry
			added = addBush(site, arid, lightOn(cellNormal(map,cp.x,cp.y,NORMAL_TO_UP),1.f), m_lush,
				m_lush && !cell[BYTE_GRASS]);
			break;
		}
		case PIECE_LITTER: {
			// 0.6 to 1 of LITTER_HALF, any turn, so the patches do not tile into a pattern
			const Int litter = (cell[BYTE_FLAGS] & CF_CONIFER) ? ATLAS_NEEDLE_LITTER : ATLAS_LEAF_LITTER;
			added = addFlat(wx, wy, t.yaw * 4.0f, LITTER_HALF * (0.6f + 0.8f * (t.scale - 0.75f)), litter,
				tinted(lightOn(cellNormal(map, cp.x, cp.y, 0.0f), 1.0f), cardTint(map, wx, wy, litter)));
			break;
		}
		case PIECE_DEAD_TREE:
			added = addTreeMesh(m_deadTrees[variant % DEAD_TREE_VARIANTS], wx, wy, t.yaw * 4.0f, DEAD_TREE_HEIGHT * t.scale,
				Vector3(DEAD_BLEACH, DEAD_BLEACH, DEAD_BLEACH), Vector3(DEAD_BLEACH, DEAD_BLEACH, DEAD_BLEACH), ROCK_DARK);
			break;
		case PIECE_FIR: {
			// a fir off snow is the Ultra forest's
			const Bool forest = cellBare(cell) != BARE_SNOW;
			added = addTreeMesh(m_firs[variant % FIR_VARIANTS], wx, wy, t.yaw * 4.0f,
				FIR_HEIGHT * (1.0f + (forest ? FIR_FOREST_SPREAD : FIR_HEIGHT_SPREAD) * (t.scale - 1.0f)),
				whiteGround(cell) ? FIR_FROSTED : forest ? FIR_FOREST : Vector3(1.0f, 1.0f, 1.0f), FIR_WOOD, FIR_DARK);
			break;
		}
		case PIECE_LOG:
			added = addFlat(wx, wy, t.yaw * 4.0f, LOG_HALF * t.scale, ATLAS_LOG, lightOn(cellNormal(map, cp.x, cp.y, 0.0f), 1.0f));
			break;
		case PIECE_TWIGS:
			added = addFlat(wx, wy, t.yaw * 4.0f, TWIG_HALF * t.scale, ATLAS_TWIGS,
				lightOn(cellNormal(map, cp.x, cp.y, 0.0f), 1.0f));
			break;
		case PIECE_PEBBLES: {
			// the ground's own colour, or grey gravel on warm sand reads as a stain; on a cliff's scatter
			// smaller and grey-olive, under the rock's brightness (a rim is open ground and keeps its own)
			const Bool scatter = scatterTier(cell) >= SCATTER_SHELF;
			added = addFlat(wx, wy, t.yaw * 4.0f, PEBBLE_HALF * t.scale * (scatter ? SCATTER_PEBBLE_SIZE : 1.0f), ATLAS_PEBBLES,
				tinted(lightOn(cellNormal(map, cp.x, cp.y, 0.0f), 1.0f),
					scatter ? scatterGroundTint(map, wx, wy, stoneTexel(ATLAS_PEBBLES)) : groundTint(map, wx, wy)));
			break;
		}
		case PIECE_STONE: {
			const Bool scatter = scatterTier(cell) >= SCATTER_SHELF;
			const Int stoneAtlas = cliffStoneCell(map, wx, wy, rockAtlas, cell);
			added = addRock(wx, wy, t.yaw * 4.0f, STONE_RADIUS * t.scale * (scatter ? SCATTER_STONE_SIZE : 1.0f),
				1.0f + 0.4f * t.fx, variant, stoneAtlas, FALSE, ROCK_SINK,
				scatter ? scatterGroundTint(map, wx, wy, stoneTexel(stoneAtlas)) : groundTint(map, wx, wy));
			break;
		}
		case PIECE_BOULDER:
			// resting on the ground at the cliff's foot, a quarter of them half buried
			added = addRock(wx, wy, t.yaw * 4.0f, BOULDER_RADIUS * t.scale, 1.0f + 0.35f * t.fy, variant,
				cliffStoneCell(map, wx, wy, rockAtlas, cell), TRUE, ROCK_SINK + ((t.rank & 3) == 0 ? BOULDER_BURY : 0.0f), groundTint(map, wx, wy));
			break;
		default:
			continue;	// a piece this switch does not know draws nothing and fills nothing
		}
		if (!added) {
			break;	// the chunk is full: what is left is the last of the cards by rank
		}
		slot.ends.push_back((UnsignedInt)m_indices.size() | ((UnsignedInt)m_vertices.size() << 16));
		slot.groups[cp.group]++;
	}
	appendShrubLeaves(slot);
	if (!uploadChunk(slot, m_vertices, m_indices)) {
		releaseSlot(slot);	// a device that has gone away: the next bake makes new buffers
	}
}

//-------------------------------------------------------------------------------------------------
/** The baked chunk into its slot's buffers, grown in BUFFER_STEP when it does not fit. */
//-------------------------------------------------------------------------------------------------
Bool W3DGrassBuffer::uploadChunk(Slot &slot, const std::vector<VertexFormatXYZNDUV1> &chunkVertices,
	const std::vector<UnsignedShort> &chunkIndices)
{
	const Int vertices = (Int)chunkVertices.size(), indices = (Int)chunkIndices.size();
	if (vertices == 0) {
		return TRUE;
	}
	if (vertices > slot.vbCapacity) {
		REF_PTR_RELEASE(slot.vb);
		slot.vbCapacity = (vertices + BUFFER_STEP - 1) / BUFFER_STEP * BUFFER_STEP;
		slot.vb = NEW_REF(DX8VertexBufferClass, (DX8_FVF_XYZNDUV1, slot.vbCapacity, DX8VertexBufferClass::USAGE_DEFAULT));
	}
	if (indices > slot.ibCapacity) {
		REF_PTR_RELEASE(slot.ib);
		slot.ibCapacity = (indices + BUFFER_STEP - 1) / BUFFER_STEP * BUFFER_STEP;
		slot.ib = NEW_REF(DX8IndexBufferClass, (slot.ibCapacity, DX8IndexBufferClass::USAGE_DEFAULT));
	}
	{
		// a WriteLock copies the whole buffer over, whatever part of it this chunk fills
		DX8VertexBufferClass::AppendLockClass lock(slot.vb, 0, vertices);
		VertexFormatXYZNDUV1 *vb = (VertexFormatXYZNDUV1 *)lock.Get_Vertex_Array();
		if (vb == NULL) {
			return FALSE;
		}
		memcpy(vb, &chunkVertices[0], vertices * sizeof(VertexFormatXYZNDUV1));
	}
	{
		DX8IndexBufferClass::AppendLockClass lock(slot.ib, 0, indices);
		UnsignedShort *ib = lock.Get_Index_Array();
		if (ib == NULL) {
			return FALSE;
		}
		memcpy(ib, &chunkIndices[0], indices * sizeof(UnsignedShort));
	}
	return TRUE;
}

//-------------------------------------------------------------------------------------------------
/** Draw the foliage in the camera frustum. From renderTrees, after the trees; never the water's
	mirror.  The sun's map takes the same chunks through drawGrassCasters. */
//-------------------------------------------------------------------------------------------------
void W3DGrassBuffer::drawGrass(CameraClass *camera, Int contentVersion, const Matrix3D &world)
{
	if (camera == NULL || ShaderClass::Is_Backface_Culling_Inverted()) return;
	const Bool active = drawable() && m_classifiedMap && m_terrain->getMap() == m_classifiedMap;
	const Bool foliage = active && TheGlobalData->m_groundFoliage && m_anyFoliage;
	const Bool blades = active && TheGlobalData->m_enhancedGrass && !m_bladeChunks.empty();
	if (!blades && m_white) {
		for (Slot &slot : m_bladeSlots) releaseSlot(slot);
		for (Slot &slot : m_fieldSlots) releaseSlot(slot);
		REF_PTR_RELEASE(m_white);
		REF_PTR_RELEASE(m_tufts);
	}
	if (!foliage && !blades) return;
	if (!makeDeviceObjects(foliage, blades)) return;

	syncLush();
	// A live switch must never show both sets of grass, even while the cache is filling.
	const Bool replace = TheGlobalData->m_enhancedGrass && (!blades || (m_white && m_tufts));
	if (m_replacedTufts != replace) {
		m_replacedTufts = replace;
		for (Slot &slot : m_slots) slot.key = -1;
	}
	const Bool withProps = foliage && m_texture;
	if (m_treeLighting != TheGlobalData->m_enhancedTrees || m_leafLighting != TheGlobalData->m_leafLightingMotion) {
		m_treeLighting = TheGlobalData->m_enhancedTrees;
		m_leafLighting = TheGlobalData->m_leafLightingMotion;
		for (Slot &slot : m_slots) {
			if (slot.groups[GROUP_FAR]) slot.dirty = TRUE;
		}
	}
	if (m_bladesWithProps != withProps) {
		m_bladesWithProps = withProps;
		for (Slot &slot : m_bladeSlots) slot.key = -1;
		for (Slot &slot : m_fieldSlots) slot.key = -1;
	}
	++m_drawFrame;

	if (contentVersion != m_contentVersion) {
		m_contentVersion = contentVersion;	// heights, lighting, time of day
		dirtyAll();
	}

	// The sway types are baked against the wind's direction; the phase walks once a client frame,
	// like the trees' (W3DTreeBuffer::drawTrees).
	const BreezeInfo &info = m_breezeForDraw;
	Real dirX = info.m_directionVec.x, dirY = info.m_directionVec.y;
	if (dirX == 0.0f && dirY == 0.0f) {
		dirX = 1.0f;
	}
	if (dirX != m_swayDirX || dirY != m_swayDirY) {
		m_swayDirX = dirX;
		m_swayDirY = dirY;
		dirtyAll();
	}

	const Coord3D focus = drawFocus(camera);

	const long long deadline = Clock_Ticks() + Clock_Ticks_Per_Second() * BUILD_BUDGET_MS / 1000;
	const Vector3 target(focus.x, focus.y, m_terrain->getDrawnHeight(focus.x, focus.y));
	const Real distance = (camera->Get_Position() - target).Length();
	Vector2 lo, hi;
	camera->Get_View_Plane(lo,hi);
	const Real span = distance*(hi.Y-lo.Y);
	GrassDetail::DenseLevel lod(span, m_lush);
	const Real detail = 1.f-GrassDetail::fade((span-150.f)/(280.f*(m_lush ? LUSH_LEAF_REACH : 1.f)));
	if (withProps) {
		drawChunks(camera, world, focus, PROPS, deadline, lod, detail);
	}
	if (blades && m_white && m_tufts) {
		stepTrodden();
		if (lod.blades > 0) drawChunks(camera, world, focus, DETAIL_GRASS, deadline, lod);
		else m_bladesShown = 0.f;
		if (lod.tufts() > 0) drawChunks(camera, world, focus, FIELD_GRASS, deadline, lod);
	}
}

void W3DGrassBuffer::drawChunks(CameraClass *camera, const Matrix3D &world, const Coord3D &focus,
	Layer layer, long long deadline, GrassDetail::DenseLevel &lod, Real leafDetail)
{
	const Bool field = layer == FIELD_GRASS;
	const Bool blades = layer != PROPS;
	const Int cells = field ? GrassDetail::PATCH_CELLS : blades ? BLADE_CELLS : m_chunkCells;
	const Int across = (m_width + cells - 1) / cells, down = (m_height + cells - 1) / cells;

	// Visit the camera frustum. Distance only prioritises pending work. A
	// fixed radius or a nearest-N cap would outline the camera on the ground.
	m_visible.clear();
	const Real chunkWorld = cells * MAP_XY_FACTOR;
	const Real origin = -m_border * MAP_XY_FACTOR;
	const auto &patches = field ? m_fieldChunks : m_bladeChunks;
	Int eligible = 0;
	for (Int cy = 0; cy < down; cy++) {
		for (Int cx = 0; cx < across; cx++) {
			const Real x0 = origin + cx * chunkWorld, y0 = origin + cy * chunkWorld;
			const Int key = cy * across + cx;
			if (blades) {
				const GrassPatch &patch = patches[key];
				if (!patch.cells) continue;
				// Include leaning tips, terrain subdivision and the blade height.
				const Real half = chunkWorld*.5f;
				const AABoxClass box(Vector3(x0+half, y0+half, (patch.low+patch.high)*.5f+5.f),
					Vector3(half+9.f*(m_lush ? LUSH_GRASS_HEIGHT : 1.f), half+9.f*(m_lush ? LUSH_GRASS_HEIGHT : 1.f),
						(patch.high-patch.low)*.5f+10.f*(m_lush ? LUSH_GRASS_HEIGHT : 1.f)));
				if (camera->Cull_Box(box)) continue;
				eligible += patch.cells;
			} else if ((m_replacedTufts && !m_propChunks[key]) || camera->Cull_Box(chunkBox(key))) continue;
			const Real dx = max(0.0f, max(x0 - focus.x, focus.x - (x0 + chunkWorld)));
			const Real dy = max(0.0f, max(y0 - focus.y, focus.y - (y0 + chunkWorld)));
			m_visible.push_back({key,dx*dx+dy*dy});
		}
	}
	if (field) {
		lod.limitField(eligible);
	} else if (blades) {
		lod.limitDetail(eligible,Int(m_visible.size()));
		if (lod.blades <= 0.f) {
			m_bladesShown = 0.f;
			return;
		}
	} else if (m_slots.size() < m_visible.size()) {
		m_slots.resize(m_visible.size());
	}
	std::sort(m_visible.begin(), m_visible.end(), [](const VisibleChunk &a, const VisibleChunk &b) {
		return a.dist != b.dist ? a.dist < b.dist : a.key < b.key;
	});
	Slot *slots = field ? m_fieldSlots : blades ? m_bladeSlots : m_slots.data();
	const Int capacity = field ? FIELD_SLOTS : blades ? BLADE_SLOTS : Int(m_slots.size());
	const Int numNear = min(Int(m_visible.size()),capacity);

	// Claim every resident, visible chunk before recycling any slot. A new
	// chunk at the leading edge of a pan must not evict one still on screen.
	m_visibleIndex.assign((size_t)across * down, -1);
	m_drawSlots.assign(numNear, nullptr);
	for (Int n = 0; n < numNear; ++n) m_visibleIndex[m_visible[n].key] = n;
	Int missing = numNear, stayed = 0, left = 0;
	for (Int i = 0; i < capacity; ++i) {
		Slot &slot = slots[i];
		if (slot.key < 0) continue;
		const Int n = m_visibleIndex[slot.key];
		if (slot.lastUsed + 1 == m_drawFrame) ++(n < 0 ? left : stayed);
		if (n < 0) continue;
		slot.lastUsed = m_drawFrame;
		m_drawSlots[n] = &slot;
		--missing;
	}

	// a slot each, nearest first.  A dirty one is rebaked, a guaranteed few a frame, and draws its old pieces
	// meanwhile (a light or height change dirties every slot, and that stays a few a frame).  A missing
	// one, which draws nothing, bakes past that while BUILD_BUDGET_MS lasts.  The clock only paces the
	// bake; nothing reaches logic.  After a jump everything is baked in this picture; blades it had no
	// time for stay out until the view has every one, and so do blades a zoom in brings into range.
	// One jump on another is the minimap dragged: the blades wait for the hand to stop.
	const Bool newView = GrassDetail::newView(stayed, left);
	const Bool moved = GrassDetail::jumped(missing, numNear, stayed, left);
	Bool jumped = moved;
	if (layer == DETAIL_GRASS) {
		const Bool bare = newView && missing > 0;
		const Bool cutIntoRange = stayed + left == 0 && lod.blades > GrassDetail::FAINT_BLADES;
		// -directorrecord's corner window draws every frame twice, each time a new view and no drag
		if (newView && (!bare || cutIntoRange)) m_bladesShown = 1.0f;
		else if (bare && m_bladesJumped && !TheObserverCamera.isWindowDrawn()) m_bladesShown = 0.0f;
		m_bladesJumped = bare;
		jumped = moved && m_bladesShown > 0.0f;
	}
	if (jumped) {
		const Int jumpBudget = layer == DETAIL_GRASS ? BLADES_JUMP_BUDGET_MS : JUMP_BUDGET_MS;
		deadline = Clock_Ticks() + Clock_Ticks_Per_Second() * jumpBudget / 1000;
	}
	if (field) {
		m_rounds = moved ? lod.rounds
			: GrassDetail::followed(m_rounds, lod.rounds, Real(GrassDetail::FIELD_TARGET) / max(eligible, 1));
		lod.rounds = m_rounds;
	} else if (blades) {
		m_blades = moved || m_bladesShown <= 0.0f ? lod.blades
			: GrassDetail::followed(m_blades, lod.blades, Real(lod.target) / (GrassDetail::DENSE_ROUNDS * max(eligible, 1)));
	}
	auto clumpsAt = [](const Slot &slot, Real share) {
		return Int(share * slot.clumps + .5f);
	};
	Int drawn = 0;
	Int builds = 0;
	Int wantedThin = 0;
	const Int threads = min((Int)MAX_BAKES, JobSystem::workerCount() + 1);
	if (blades && (Int)m_bakes.size() != threads) m_bakes.resize(threads);
	const Int batch = jumped ? threads : min((Int)PAN_BAKES, threads);
	// Ultra's chunks are a quarter the area, so four times as many a frame keeps a light change crossing
	// the screen as fast as on High; blades rebake one batch a frame over their 176 slots on every step
	const Int lushShare = (CHUNK_CELLS / m_chunkCells) * (CHUNK_CELLS / m_chunkCells);
	const Int guaranteed = blades ? max((Int)BUILDS_PER_FRAME, batch) : BUILDS_PER_FRAME * lushShare;
	auto mayBuild = [&]() {
		return builds < guaranteed || Clock_Ticks() < deadline;
	};
	Int queued = 0;
	auto finishQueued = [&]() {
		finishBakes(queued);
		queued = 0;
	};
	auto bake = [&](Slot &slot, Int key) {
		if (!blades) {
			buildChunk(slot, key);
			return;
		}
		readBlades(m_bakes[queued++], slot, key, field);
		if (queued == batch) finishQueued();
	};
	for (Int n = 0; n < numNear; n++) {
		const Int key = m_visible[n].key;
		Slot *&slot = m_drawSlots[n];
		// a zoom in wants more of a patch than was worth uploading from afar
		const Bool tooFew = slot && layer == DETAIL_GRASS && clumpsAt(*slot, m_blades) > (Int)slot->ends.size();
		// the old pieces of a dirty one still cover its ground: what covers none goes first
		if (slot && ((slot->dirty && builds + missing < guaranteed) || (tooFew && mayBuild()))) {
			bake(*slot, key);
			builds++;
		} else if (slot == NULL && mayBuild()) {
			// a free slot, or the one drawn longest ago that this frame has not claimed
			for (Int i = 0; i < capacity; i++) {
				if (slots[i].key < 0) {
					slot = &slots[i];
					break;
				}
				if (slots[i].lastUsed != m_drawFrame && (slot == NULL || slots[i].lastUsed < slot->lastUsed)) {
					slot = &slots[i];
				}
			}
			if (slot) {
				slot->lastUsed = m_drawFrame;
				bake(*slot, key);
				builds++;
				missing--;	// a failed upload too, or one bad patch would keep every blade out
			}
		}
	}
	if (queued > 0) finishQueued();
	for (Int n = 0; n < numNear; n++) {
		Slot *slot = m_drawSlots[n];
		if (slot == NULL || slot->key != m_visible[n].key) {
			continue;	// not baked yet, or its upload failed
		}
		slot->drawnThin = 0;
		slot->drawnLeaves = 0;
		if (slot->ends.empty()) continue;
		if (!blades) {
			wantedThin += slot->groups[GROUP_THIN] + slot->groups[GROUP_THIN_FLAT];
			slot->drawnLeaves = Int(slot->leafCount * leafDetail);
		}
		m_drawSlots[drawn++] = slot;
	}
	m_drawSlots.resize(drawn);
	if (layer == DETAIL_GRASS) {
		// the field covers for blades that are out: lod.tufts() follows lod.blades
		m_bladesShown = GrassDetail::bladesShown(m_bladesShown, jumped, missing);
		lod.blades = m_blades * m_bladesShown;
		if (lod.blades <= 0.f) return;
	}
	if (m_drawSlots.empty()) return;
	// Apply one density across the view. The same ranked subset of each
	// chunk is retained, including at the old 480-unit draw limit.
	const Real budget = wantedThin > MAX_DRAWN_THIN ? (Real)MAX_DRAWN_THIN / wantedThin : 1.0f;

	const Real fraction = field ? lod.rounds / GrassDetail::ROUNDS : lod.blades;
	beginDraw(world, FALSE, layer, lod.tufts(), lod.spread());
	for (Slot *entry : m_drawSlots) {
		Slot &slot = *entry;
		if (blades) {
			// Every prefix spans the patch. A zoom changes just the draw count.
			drawPieces(slot, 0, min(clumpsAt(slot, fraction), (Int)slot.ends.size()));
			continue;
		}
		slot.drawnThin = Int(slot.groups[GROUP_THIN] * budget + .5f);
		const Int flat = Int(slot.groups[GROUP_THIN_FLAT] * budget + .5f);
		PieceRange ranges[2];
		screenRanges(slot.groups, slot.drawnThin, flat, ranges);
		drawPieces(slot, ranges[0].first, ranges[0].count);
		drawPieces(slot, ranges[1].first, ranges[1].count);
	}
	if (!blades) drawShrubLeaves(m_drawSlots);
	if (layer == DETAIL_GRASS && lod.blades > .2f) {
		// Fade contact shading with density across the whole view.
		DX8Wrapper::Set_Shader(contactShader);
		DX8Wrapper::Apply_Render_State_Changes();
		W3DShaderManager::setShroudTex(1);
		const Vector4 contact(0, -1, GrassDetail::fade((lod.blades-.2f)/.8f), -1);
		DX8Wrapper::Set_Vertex_Shader_Constant(20, &contact, 1);
		for (const Slot *entry : m_drawSlots) {
			const Slot &slot = *entry;
			if (!slot.contactCells || clumpsAt(slot, fraction) == 0) continue;
			const UnsignedInt end = slot.ends.back();
			DX8Wrapper::Set_Texture(0, slot.contact);
			drawRange(slot, end & 0xffff, slot.contactCells*24, end >> 16, slot.contactCells*9);
		}
	}
	endDraw();
}

//-------------------------------------------------------------------------------------------------
/** The sun's map.  The chunks the screen drew last are the ones round the view, which is what the
	sun's box covers; each casts what the screen showed of it, the flat cards left out, through the
	same program, sway and leaf detail. The pixel side is the screen's: the
	atlas's alpha tested at GRASS_ALPHAREF, so a tuft casts its blades and not its card. */
//-------------------------------------------------------------------------------------------------
Int W3DGrassBuffer::drawGrassCasters(CameraClass *sunCamera, const Matrix3D &world)
{
	if (!drawable() || !TheGlobalData->m_groundFoliage || !m_anyFoliage || sunCamera == NULL || m_vertexShader == NULL || m_texture == NULL
		|| m_terrain == NULL || m_terrain->getMap() == NULL) {
		return 0;
	}
	m_drawSlots.clear();
	for (Slot &slot : m_slots) {
		if (slot.key < 0 || slot.lastUsed != m_drawFrame || slot.ends.empty()) continue;
		if (!sunCamera->Cull_Box(chunkBox(slot.key))) m_drawSlots.push_back(&slot);
	}
	if (m_drawSlots.empty()) return 0;
	Int pieces = 0;
	beginDraw(world, TRUE);
	for (const Slot *slot : m_drawSlots) {
		PieceRange ranges[2];
		casterRanges(slot->groups, slot->drawnThin, ranges);
		drawPieces(*slot, ranges[0].first, ranges[0].count);
		drawPieces(*slot, ranges[1].first, ranges[1].count);
		pieces += ranges[0].count + ranges[1].count;
	}
	drawShrubLeaves(m_drawSlots);
	endDraw();
	return pieces;
}

//-------------------------------------------------------------------------------------------------
/** Ground target for projected size and chunk build order. */
//-------------------------------------------------------------------------------------------------
Coord3D W3DGrassBuffer::drawFocus(CameraClass *camera) const
{
	Coord3D focus;
	focus.set(0.0f, 0.0f, 0.0f);
	if (TheTacticalView) {
		TheTacticalView->getPosition(&focus);
	} else if (camera) {
		const Vector3 eye = camera->Get_Position();
		focus.set(eye.X, eye.Y, 0.0f);
	}
	return focus;
}

//-------------------------------------------------------------------------------------------------
/** A chunk's box: its cells, the ground's whole height range and the tallest fir over it, and past
	its edge by what a fir's tiers or a dead tree's branches lean over it. */
//-------------------------------------------------------------------------------------------------
AABoxClass W3DGrassBuffer::chunkBox(Int key) const
{
	const Real chunkWorld = m_chunkCells * MAP_XY_FACTOR;
	const Real origin = -m_border * MAP_XY_FACTOR;
	const Real x0 = origin + (key % m_chunksX) * chunkWorld, y0 = origin + (key / m_chunksX) * chunkWorld;
	const Real reach = m_lush ? LUSH_MESH_REACH : BIG_MESH_REACH;
	const Real minZ = m_terrain->getMinHeight(), maxZ = m_terrain->getMaxHeight() + FIR_HEIGHT * 1.5f;
	return AABoxClass(Vector3(x0 + chunkWorld * 0.5f, y0 + chunkWorld * 0.5f, (minZ + maxZ) * 0.5f),
		Vector3(chunkWorld * 0.5f + reach, chunkWorld * 0.5f + reach, (maxZ - minZ) * 0.5f + 1.0f));
}

void W3DGrassBuffer::drawShrubLeaves(const std::vector<Slot *> &slots)
{
	if (!m_shrubLeaf) return;
	bool bound = false;
	for (const Slot *slot : slots) {
		if (!slot->drawnLeaves) continue;
		if (!bound) {
			DX8Wrapper::Set_Texture(0,m_shrubLeaf);
			bound = true;
		}
		const UnsignedInt end = slot->ends.back();
		drawRange(*slot,end & 0xffff,slot->drawnLeaves*ShrubArt::leafIndices,
			end >> 16,slot->drawnLeaves*ShrubArt::leafVertices);
	}
}

void W3DGrassBuffer::drawPieces(const Slot &slot, Int first, Int count)
{
	if (count <= 0 || first < 0 || first + count > (Int)slot.ends.size()) {
		return;
	}
	const Int startIndex = first == 0 ? 0 : (Int)(slot.ends[first - 1] & 0xFFFF);
	const UnsignedInt end = slot.ends[first + count - 1];
	const Int indices = (Int)(end & 0xFFFF) - startIndex, vertices = (Int)(end >> 16);
	drawRange(slot, startIndex, indices, 0, vertices);
}

void W3DGrassBuffer::drawRange(const Slot &slot, Int startIndex, Int indices, Int firstVertex, Int vertices)
{
	if (indices <= 0) {
		return;
	}
	DX8Wrapper::Set_Index_Buffer(slot.ib, 0);
	DX8Wrapper::Set_Vertex_Buffer(slot.vb);
	DX8Wrapper::Apply_Render_State_Changes();
	// the declaration beside the shader, every draw: the FVF the buffer set has no slot the sway
	// rides in (the w3d-renderer rule's black-trees trap)
	LPDIRECT3DDEVICE9 dev = DX8Wrapper::_Get_D3D_Device();
	if (dev) {
		dev->SetVertexDeclaration(m_vertexDeclaration);
	}
	DX8Wrapper::Set_Vertex_Shader(m_vertexShader);
	DX8Wrapper::Draw_Triangles(startIndex, indices / 3, firstVertex, vertices);
}

void W3DGrassBuffer::endDraw(void)
{
	DX8Wrapper::Set_Vertex_Format(DX8_FVF_XYZNDUV1);
	DX8Wrapper::Set_Pixel_Shader(NULL);
	DX8Wrapper::Invalidate_Cached_Render_States();	// the alpha reference and the stages went in behind the wrapper
}

//-------------------------------------------------------------------------------------------------
/** The tree pass's states, constants and shroud (W3DTreeBuffer::drawTrees), the screen's and the
	sun's map's alike but for the shroud, which a shadow's shape never takes.  The world matrix is the
	terrain's, set only here, past every way out, so a frame without grass sets nothing: apply before
	reading the transforms back, or the device hands over whatever was drawn last. */
//-------------------------------------------------------------------------------------------------
void W3DGrassBuffer::beginDraw(const Matrix3D &world, Bool sunPass, Layer layer,
	Real coverage, Real spread)
{
	const Bool blades = layer == DETAIL_GRASS;
	const Bool field = layer == FIELD_GRASS;
	const BreezeInfo &info = m_breezeForDraw;
	DX8Wrapper::Set_Transform(D3DTS_WORLD, world);
	DX8Wrapper::Apply_Render_State_Changes();
	D3DXMATRIX mat, matProj, matView, matWorld;
	DX8Wrapper::_Get_DX8_Transform(D3DTS_WORLD, *(Matrix4x4*)&matWorld);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_VIEW, *(Matrix4x4*)&matView);
	DX8Wrapper::_Get_DX8_Transform(D3DTS_PROJECTION, *(Matrix4x4*)&matProj);
	D3DXMatrixMultiply(&mat, &matView, &matProj);
	D3DXMatrixMultiply(&mat, &matWorld, &mat);
	D3DXMatrixTranspose(&mat, &mat);

	// Solid triangles already have the blade silhouette. Skip the atlas
	// alpha test so the GPU can reject hidden samples before shading them.
	ShaderClass shader(grassShader);
	if (blades) shader.Set_Alpha_Test(ShaderClass::ALPHATEST_DISABLE);
	DX8Wrapper::Set_Shader(shader);
	DX8Wrapper::Set_Texture(0, blades ? m_white : field ? m_tufts : m_texture);
	DX8Wrapper::Set_Texture(1, NULL);
	DX8Wrapper::Set_DX8_Texture_Stage_State(0, D3DTSS_TEXCOORDINDEX, 0);
	DX8Wrapper::Set_DX8_Texture_Stage_State(1, D3DTSS_TEXCOORDINDEX, 1);
	DX8Wrapper::Apply_Render_State_Changes();
	if (!sunPass) {
		W3DShaderManager::setShroudTex(1);
		DX8Wrapper::Apply_Render_State_Changes();
	}
	// the sun's map is coarser than the screen, so a tuft there reads a smaller mip whose averaged
	// alpha falls under the screen's cut: cut lower, or the shadow comes out thin and blotchy
	// Reveal the densest parts of the tufts first as the real blades recede.
	const Int alpha = field ? Int(255.f - coverage*(144.f + 36.f*spread)) : sunPass ? GRASS_SUN_ALPHAREF : GRASS_ALPHAREF;
	DX8Wrapper::Set_DX8_Render_State(D3DRS_ALPHAREF, alpha);

	// c4 world-view-projection, c8 still, c9..c18 sway, c19/c20 field projection and lighting
	// (Direct3D 11's grass program), c21 the leaves, c22 the trodden grass, c32/c33 the shroud
	DX8Wrapper::Set_Vertex_Shader_Constant(4, &mat, 4);
	const bool leaves = m_leafLighting && layer == PROPS && !sunPass;
	Vector4 still(0, 0, 0, blades ? 0.f : field ? 1.f : leaves ? 2.f : -1.f);
	DX8Wrapper::Set_Vertex_Shader_Constant(8, &still, 1);
	if (leaves) {
		const Coord3D &ray = TheGlobalData->m_terrainLightPos[0];
		const RGBColor &sun = TheGlobalData->m_terrainDiffuse[0];
		const float light = Leaves::sunlight(matView._13,matView._23,ray.x,ray.y,(sun.red+sun.green+sun.blue)*.66f);
		const float seconds = TheGameLogic ? (float)TheGameLogic->getFrame()/LOGICFRAMES_PER_SECOND : 0;
		Vector4 leaf(seconds,light,TheGlobalData->m_useTreeSway ? 1.f : 0.f,0);
		DX8Wrapper::Set_Vertex_Shader_Constant(21,&leaf,1);
	}
	for (Int k = 0; k < SWAY_TYPES; k++) {
		Real bend = info.m_lean + SWAY_GAIN * info.m_intensity * WWMath::Sin(m_phase - 2.0f * PI * k / SWAY_TYPES);
		bend = WWMath::Clamp(bend, -SWAY_MAX, SWAY_MAX);
		const Real s = WWMath::Sin(bend);
		Vector4 sway(m_swayDirX * s, m_swayDirY * s, WWMath::Cos(bend) - 1.0f, blades ? s : 0);
		DX8Wrapper::Set_Vertex_Shader_Constant(9 + k, &sway, 1);
	}
	// c22: a world point's place in the map of trodden grass, and 1 for blades that pack their roots
	// (BladeBake::packsRoots) or 2 once anything lies.  The bushes and the stones of the props are wider
	// than a tread and stand.
	Vector4 trodden(0, 0, 0, 0);
	if ((blades || field) && Direct3D11_Present_Is_Enabled()) {
		trodden.W = 1.0f;
		if (!m_trodden.isQuiet() && Direct3D11_Holds_Trodden_Grass())
			trodden.Set(1.0f / (m_width * MAP_XY_FACTOR), 1.0f / (m_height * MAP_XY_FACTOR), m_border * MAP_XY_FACTOR, 2.0f);
	}
	DX8Wrapper::Set_Vertex_Shader_Constant(22, &trodden, 1);
	Vector4 projection(0,0,0,0);
	if (field) {
		// Give the tips depth as the view steepens. Keep the roots planted.
		// The clip W row points into the scene regardless of view handedness.
		const float length = sqrtf(mat._41*mat._41 + mat._42*mat._42);
		const float lean = .42f + 1.04f*GrassDetail::fade((fabsf(matView._33)-.6f)*2.5f) + .55f*spread;
		const float scale = lean / max(length, .01f);
		projection.Set(mat._41*scale, mat._42*scale, 0, 0);
	}
	DX8Wrapper::Set_Vertex_Shader_Constant(19, &projection, 1);
	// c20.y selects regular foliage (zero), sunlit blades (positive) or contacts
	// (negative). A dim sun also reduces the glint during the day/night cycle.
	const RGBColor &sun = TheGlobalData->m_terrainDiffuse[0];
	const Real sunlight = blades ? WWMath::Clamp((sun.red + sun.green + sun.blue)*.66f, 0.f, 1.f) : 0.f;
	Vector4 lighting(field ? spread : 0.f, sunlight, 1.f, field ? 1.f : blades ? -1.f : 0.f);
	DX8Wrapper::Set_Vertex_Shader_Constant(20, &lighting, 1);
	W3DShroud *shroud = m_terrain->getShroud();
	if (shroud) {
		Real width = shroud->getCellWidth();
		Real height = shroud->getCellHeight();
		Vector4 offset(-(float)shroud->getDrawOriginX() + width, -(float)shroud->getDrawOriginY() + height, 0, 0);
		DX8Wrapper::Set_Vertex_Shader_Constant(32, &offset, 1);
		offset.Set(1.0f / (width * shroud->getTextureWidth()), 1.0f / (height * shroud->getTextureHeight()), 1, 1);
		DX8Wrapper::Set_Vertex_Shader_Constant(33, &offset, 1);
	} else {
		Vector4 offset(0, 0, 0, 0);
		DX8Wrapper::Set_Vertex_Shader_Constant(32, &offset, 1);
		DX8Wrapper::Set_Vertex_Shader_Constant(33, &offset, 1);
	}
}

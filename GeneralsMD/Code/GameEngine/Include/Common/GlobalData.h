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

// FILE: GlobalData.h /////////////////////////////////////////////////////////////////////////////
// Global data used by both the client and logic
// Author: trolfs, Michae Booth, Colin Day, April 2001
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _GLOBALDATA_H_
#define _GLOBALDATA_H_

#include "Common/GameCommon.h"	// ensure we get DUMP_PERF_STATS, or not
#include "Common/AsciiString.h"
#include "Common/GameType.h"
#include "Common/GameMemory.h"
#include "Common/SubsystemInterface.h"
#include "GameClient/Color.h"
#include "Common/STLTypedefs.h"
#include "Common/GameCommon.h"
#include "Common/Money.h"
#include "Common/WindowMode.h"

// FORWARD DECLARATIONS ///////////////////////////////////////////////////////////////////////////
struct FieldParse;
enum _TerrainLOD : Int;
class GlobalData;
class INI;
class WeaponBonusSet;
enum BodyDamageType : Int;
enum AIDebugOptions : Int;

// PUBLIC /////////////////////////////////////////////////////////////////////////////////////////

const Int MAX_GLOBAL_LIGHTS	= 3;

//-------------------------------------------------------------------------------------------------
/** When a unit wears a health bar.
	*
	* Retail drew one only for the selected unit and the one under the cursor.  This fork made them
	* permanent, which reads a battle at a glance and turns a peaceful base into a wall of green.
	* Both are defensible, so both are here, with the useful middle in between. */
enum HealthBarModeType
{
	HEALTH_BAR_ALWAYS			= 0,	///< every unit, all the time
	HEALTH_BAR_SMART			= 1,	///< anything hurt, plus the selection and whatever is under the cursor
	HEALTH_BAR_SELECTION	= 2,	///< the selection and whatever is under the cursor, the way retail did it
	HEALTH_BAR_NEVER			= 3,	///< none, ever

	HEALTH_BAR_MODE_COUNT	= 4,
};

/// -team left a slot alone: its team comes from -teams, or none
enum { AUTO_SKIRMISH_TEAM_UNSET = -2 };

/** The mouse: Zero Hour 1.04's clicks, drags and edge scroll, or this fork's own (right button orders,
	* left drag selects with shift adding, the camera drag and the wider edge band).  Picked for each run
	* by -mouse, Classic without it.  Client only, and never read by GameLogic. */
enum { MOUSE_STYLE_CLASSIC = 0, MOUSE_STYLE_REFORGED = 1, MOUSE_STYLE_COUNT = 2 };

/** The language the game's words are shown in.  English is the string table EA shipped; every other
	* entry names a translation GameText lays over it.  Speech and video stay what the install has. */
enum TextLanguageType
{
	TEXT_LANGUAGE_ENGLISH	= 0,
	TEXT_LANGUAGE_TURKISH	= 1,
	TEXT_LANGUAGE_GERMAN	= 2,
	TEXT_LANGUAGE_UKRAINIAN	= 3,
	TEXT_LANGUAGE_RUSSIAN	= 4,
	TEXT_LANGUAGE_FRENCH	= 5,
	TEXT_LANGUAGE_ARABIC	= 6,
	TEXT_LANGUAGE_PERSIAN	= 7,

	TEXT_LANGUAGE_COUNT		= 8,
};

/** The LightingStyle option.  Classic draws a map's lights as the map gives them; Reforged takes
	* the same lights and moves weight from the flat ambient and the fill lights to the sun, cools the
	* ambient (reforgeLighting), deepens the sun's shadow to match, and grades the
	* Direct3D 11 picture.  Client only: nothing in GameLogic reads a light. */
enum LightingStyleType
{
	LIGHTING_STYLE_CLASSIC	= 0,
	LIGHTING_STYLE_REFORGED	= 1,

	LIGHTING_STYLE_COUNT		= 2,
};

/** How a render scale below 100 comes up to the screen on Direct3D 11. */
enum UpscalerType
{
	UPSCALER_BILINEAR	= 0,
	UPSCALER_EASU			= 1,	///< FidelityFX Super Resolution 1's edge adaptive upsampling
	UPSCALER_DLSS			= 2,	///< NVIDIA's DLSS Super Resolution, at 100 too; EASU where it cannot run

	UPSCALER_COUNT		= 3,
};

/** Depth of field on Direct3D 11: none, a lens in cutscenes, the freecam and the menu's map, or that
	and a light tilt-shift over the top and bottom of the screen in play. */
enum DepthOfFieldType
{
	DEPTH_OF_FIELD_OFF				= 0,
	DEPTH_OF_FIELD_CINEMATIC	= 1,
	DEPTH_OF_FIELD_TILT_SHIFT	= 2,

	DEPTH_OF_FIELD_COUNT			= 3,
};

/** The device the game draws with, from the next start; -d3d9 still wins for one run. */
enum GraphicsApiType
{
	GRAPHICS_API_D3D11	= 0,
	GRAPHICS_API_D3D9		= 1,

	GRAPHICS_API_COUNT	= 2,
};

/** The AI profile knobs -aiknobsoff can switch off for a measurement. */
enum
{
	AIKNOB_ENGAGE_GATE	= 1,
	AIKNOB_ANSWER_ARMY	= 2,
	AIKNOB_MASS_UNIT		= 4,
	AIKNOB_BASE_WATCH		= 8,
	AIKNOB_STRIKE_DODGE	= 16,
	AIKNOB_DEFENSE_QUEUE	= 32,	///< the scripts' base defences go down on the frame they are asked for, as before they queued
	AIKNOB_COST_MAP			= 64,	///< the influence map stamps build cost against everything, as before it stamped threat by target class
	AIKNOB_ABILITIES		= 128,	///< its units never press their own buttons, and its matchups credit no weapon only a button fires
	AIKNOB_MAP_LAYERS		= 256,	///< the influence map without its still, worth, hazard and memory layers, its gun shapes and its front line, as before them
	AIKNOB_FOREIGN_TECH	= 512,	///< no other side's tech tree: a foreign dozer or Command Center is left as before, and nothing goes after one (ForeignTech 0)
	AIKNOB_SECOND_BASE	= 1024,	///< a base away from home is a war factory on the rung's timer, as before it was a Command Center founded once home is full
	AIKNOB_KILL_ZONES		= 2048,	///< no loss map, no hold on attacks that do not beat the known guns, no regrouping instead of a lone hunt, the enemy's defences not in the pressure, as before them
	AIKNOB_PRESSURE			= 4096,	///< no spare guards sent from home, the gun hold a flat 180 game seconds and the smallest attack rising past Hard, as before 2026-11-23
	AIKNOB_TEAM_PLAY		= 8192,	///< a Normal seat neither joins an ally's attack nor sends its home units into an ally's hit base, as before 2026-11-27
	AIKNOB_DEAR_PULL		= 16384,	///< a hurt unit at rank 0 fights on however dear it was, as before 2026-11-27
	AIKNOB_HOME_STRETCH	= 32768,	///< a plan entry moved off an unsafe spot looks inside the base only, never on the stretched edge behind it, as before 2026-11-27
	AIKNOB_IDENTITY			= 65536,	///< no general's own moves (AIIdentity.h): every general plays the shared AI, as before 2026-11-27
	AIKNOB_MENDERS			= 131072,	///< a hurt unit pulled out is sent to a repair or heal dock only, never into a heal aura or a tunnel, as before 2026-11-27
	AIKNOB_BIB_GAP			= 262144,	///< the AI's three-cell building margin counted twice on the other building's short side, EA's sum, as before 2026-11-27
	AIKNOB_DEAR_STAY		= 524288,	///< a hurt dear unit is pulled out of a fight its team is winning too, as before 2026-11-27
	AIKNOB_ROUTE_HOME		= 1048576,	///< a hurt unit pulled out to a dock or tunnel walks there straight, through what the map shows, as before 2026-11-27
	AIKNOB_ROCKVEE			= 2097152,	///< a transport kites at its own gun's reach, and riders board in the order they were found, as before 2026-11-27
	AIKNOB_SCOUTING			= 4194304,	///< scouts walk the start positions only, reveal powers wait for the scripts, and an enemy's shape is read through the fog, as before 2026-11-27
	AIKNOB_POWER_HOLD		= 8388608,	///< a ready strike fires at once on whatever it finds, as before 2026-11-27
	AIKNOB_HARASS				= 16777216,	///< only the Raider raids, and its raiders never withdraw, as before 2026-11-27
	AIKNOB_GARRISON			= 33554432,	///< no unit is sent to clear an enemy-held building, as before 2026-11-27
	AIKNOB_ATTENTION		= 67108864,	///< no attention budget: the micro looks at every unit on every turn, as before 2026-11-27
	AIKNOB_FLANK				= 134217728,	///< a wave walks its authored road however gunned, as before 2026-11-27
	AIKNOB_SIEGE_LEAD		= 268435456,	///< a siege gun out with a wave walks SHELL_WALK for a defence at every rating, as before 2026-11-27
	AIKNOB_PLANS				= 536870912,	///< a Random seat draws any of thirteen personalities alike, as before 2026-11-27
	AIKNOB_AMBUSH				= 1073741824,	///< no ambush tunnel, and the raiders never wait in the network, as before 2026-11-27; the last bit an Int mask holds
};

/** ... and the knobs past the first mask's 31 bits, in m_aiKnobsOffMask2, by the same -aiknobsoff names. */
enum AIKnobsOff2
{
	AIKNOB2_BROKE_CENTER	= 1,	///< a broke seat with a supply center asked for rebuilds its other buildings first, as before 2026-11-27
	AIKNOB2_BUILDERS			= 2,	///< no builder escort or flight, no builder floor, no repairs, no Command Center rebuild or backup, as before 2026-11-29
	AIKNOB2_PLACEMENT_WAIT	= 4,	///< a home search that found no room is asked again on the next pass, as before 2026-12-07
	AIKNOB2_NARROW_ROOM		= 8,	///< the map-wide walk and the dozer's search never retry at one cell round the buildings, as before 2026-12-19
};

//-------------------------------------------------------------------------------------------------
/** Global data container class
  *	Defines all global game data used by the system
	* @todo Change this entire system. Otherwise this will end up a huge class containing tons of variables,
	* and will cause re-compilation dependancies throughout the codebase. 
  * OOPS -- TOO LATE! :) */
//-------------------------------------------------------------------------------------------------
class GlobalData : public SubsystemInterface
{

public:

	GlobalData();
	virtual ~GlobalData();

	void init();
	void reset();
	void update() { }

	Bool setTimeOfDay( TimeOfDay tod );		///< Use this function to set the Time of day;

	/// Whether the dynamic LOD follows the frame rate this run: the player's (or the preset's) setting,
	/// unless -noDynamicLOD turned it off.  Read this, not m_enableDynamicLOD, wherever the running game
	/// acts on it; m_enableDynamicLOD is the preference the options menu shows and saves.
	Bool isDynamicLODEnabled() const { return m_enableDynamicLOD && !m_noDynamicLODOverride; }
	/// The particle ceiling in force: -particlecap's, or the options slider's MaxParticleCount.
	Int getEffectiveParticleCap() const { return (m_particleCapOverride > 0) ? m_particleCapOverride : m_maxParticleCount; }
	/// The Direct3D 11 particle ring in force: -gpuparticles' (0 included, which is off), or the detail preset's.
	Int getEffectiveGpuParticleCapacity() const { return (m_gpuParticleCapacityOverride >= 0) ? m_gpuParticleCapacityOverride : m_gpuParticleCapacity; }

	static void parseGameDataDefinition( INI* ini );

	//-----------------------------------------------------------------------------------------------
	struct TerrainLighting
	{
		RGBColor ambient;
		RGBColor diffuse;
		Coord3D lightPos;
	};

	//-----------------------------------------------------------------------------------------------
	//-----------------------------------------------------------------------------------------------
	//-----------------------------------------------------------------------------------------------

	AsciiString m_mapName;  ///< hack for now, this whole this is going away
	AsciiString m_moveHintName;
	Bool m_useTrees;
	Bool m_useTreeSway;
	Bool m_useDrawModuleLOD;
	Bool m_useHeatEffects;
	Bool m_useFpsLimit;
	Bool m_dumpAssetUsage;
	Int m_framesPerSecondLimit;
	Int	m_chipSetType;	///<See W3DShaderManager::ChipsetType for options
	Bool m_windowed;
	Int m_windowMode;					///< WindowModeType: fullscreen, borderless or windowed.  m_windowed
														///< is derived from it and is what the device layer reads.
	Int m_fullscreenScaling;	///< FullscreenScalingType: a fullscreen picture of another shape stretched or barred
	AsciiString m_monitor;		///< the monitor the game is on, as its GDI device name ("\\.\DISPLAY2");
														///< empty is the primary.  See Common/Monitors.h.
	Int m_msaaLevel;					///< multisampling, as an index into the levels the options menu offers
	Bool m_vsync;						///< wait for the monitor; off is the uncapped picture the frame-rate cap removal shipped
	Int m_frameRateLimit;			///< "FrameRateLimit": the player's picture cap as a level, frameRateLimitForLevel gives the rate
	Bool m_noFrameRateCap;		///< -noFPSLimit: no picture cap at all, the shell's 60 included
	Bool m_direct3D11;			///< draw and present through the Direct3D 11 backend; -d3d9 and -headless turn it off
	AsciiString m_direct3D11DumpPath;	///< -dx11dump: where to write each generated program
	AsciiString m_direct3D11PostChain;	///< -dx11post: the effects run over the finished D3D11 frame
	Int m_xResolution;
	Int m_yResolution;
	Int m_maxShellScreens;  ///< this many shells layouts can be loaded at once
	Bool m_useCloudMap;
	Int  m_use3WayTerrainBlends;	///< 0 is none, 1 is normal, 2 is debug.
	Bool m_useLightMap;
	Bool m_bilinearTerrainTex;
	Bool m_trilinearTerrainTex;
	Bool m_multiPassTerrain;
	Bool m_adjustCliffTextures;
	Bool m_stretchTerrain;
	Bool m_useHalfHeightMap;
	Bool m_drawEntireTerrain;
	_TerrainLOD m_terrainLOD;
	Bool m_enableDynamicLOD;
	Bool m_noDynamicLODOverride;	// "-noDynamicLOD": off for this run, whatever the static preset or Options.ini set
	Bool m_enableStaticLOD;
	Int m_terrainLODTargetTimeMS;
	Bool m_useAlternateMouse;			///< EA's Alternate Mouse Setup under the Classic mouse, Options.ini UseAlternateMouse, off by default (client only)
	Bool m_useAlternateMouseReforged;	///< the same box under the Reforged mouse, Options.ini UseAlternateMouseReforged, on by default (client only)
	Bool m_clientRetaliationModeEnabled;
	Bool m_doubleClickAttackMove;
	Bool m_rightMouseAlwaysScrolls;
	Bool m_useCloudPlane;
	Bool m_useShadowVolumes;
	Bool m_useShadowVolumesForSkins;	// "UseShadowVolumesForSkins": also cast volume shadows off skinned meshes
	Bool m_useShadowDecals;
	Bool m_shadowsForProjectiles;	// "ShadowsForProjectiles": missiles and bombs that have no shadow of their own get a decal one
	Bool m_startAtMaxZoom;					// "OpenAtMaxZoom" in Options.ini: a game opens as far out as the wheel goes, not 300 over the ground
	Int m_missionGameSpeedPercent;	// "MissionGameSpeed" in Options.ini: the game speed a campaign or challenge mission starts at, a PLAYER_GAME_SPEED_PERCENTS value; wall pacing only
	Bool m_shadowsForProps;				// "ShadowsForProps": fences, rubbish, shrubs - scenery the art gave no shadow at all
	Bool m_shadowsForParticles;		// "ShadowsForParticles": big alpha-blended particle clouds drop a soft blob on the ground
	Bool m_volumetricSmokeShadows;	// "VolumetricSmokeShadows": smoke and dust shade the world and themselves through the sun's map (Direct3D 11)
	Bool m_smokeFireLighting;		// "SmokeFireLighting": smoke takes light from the fire beside it
	Bool m_smoothMotion;				// R1: on a display faster than the logic, models drawn between their last two logic states (W3DSmoothMotion.h); -nosmoothmotion turns it off
	Bool m_smoothMotionAnyDisplay;	// -smoothmotion: the same whatever the display's refresh rate
	Int m_waterStyle;					// "ReforgedWater": 0 = Classic, 1 = Reforged; applied between render frames
	Int m_waterReflection;			// "WaterReflection": 0 = Legacy, 1 = SSR, 2 = Hybrid; Reforged water
	Bool m_waterReflectionEnabled; // scene reflections; remembers the selected mode
	Int m_waterFftResolution;		// 0 = Low (128), 1 = High (256)
	Int m_waterRefractionQuality; // 0 = Full, 1 = Simple, 2 = Off
	Int m_waterReflectionDetail; // 0 = Low, 1 = High planar resolution
	Int m_cloudStyle;					// "CloudStyle": 0 = Classic (default), 1 = Volumetric (when supported)
	Bool m_explosionDebrisTrails;	// "DebrisTrails": blasts throw smoke-trailing fragments and burning shrapnel
	Int m_shadowQuality;				// "ShadowQuality": the sun's depth map at 1024, 2048 or 4096 texels a side, or 4096 and ray traced (Direct3D 11)
	Int m_graphicsQuality;			// "GraphicsQuality": where the options menu's Performance / Quality slider stands; Custom takes the particle ring from the preset at or below it
	Bool m_classicGraphics;				// "ClassicGraphics": the game's own art, tile, shadows and picture; read at startup
	Bool m_detailedModels;				// "DetailedModels": the rebuilt models' archives mount under the Reforged look; read at startup by Win32BIGFileSystem, not from here
	Bool m_hdTextures;						// "HDTextures": the upscaled texture and ground archives mount under the Reforged look; read at startup by Win32BIGFileSystem, not from here
	Int m_lightingStyle;					// "LightingStyle": LightingStyleType; the map's lights are rebalanced as each map loads
	Bool m_shadowMap;							// "-shadowmap": draw the casters into the sun's depth buffer as well
	Bool m_shadowMapReport;				// "-shadowmapreport": log what ended up in that buffer, once a second
	Bool m_vertexTerrainSun;			// "-vertexTerrainSun": the ground keeps EA's per-vertex sun on Direct3D 11 too, the before half of a picture
	Bool m_noTerrainSubdivide;		// "-noTerrainSubdivide": the ground keeps EA's two triangles a cell on Direct3D 11 too, the before half of a picture
	Int m_rockWalls;							// "-rockWalls": the rock (W3DCliffWallBuffer::Rock) every map's cliffs are drawn as, 0 for the map's own word
	Bool m_shadowMapOldCasters;		// "-shadowmapoldcasters": every caster through the mesh renderer, none instanced
	Bool m_rtShadows;							// "-rtShadows": the sun's shadows traced on Direct3D 11, one ray a pixel, in place of the map
	Bool m_shadowMapOnly;					// "-shadowmaponly": the map's shadows with the stencil volumes' own darkening off
	Real m_shadowMapPenumbra;			// "-shadowtune": penumbra per world unit of gap under the caster, 0 for the built-in
	Real m_shadowMapSkyFill;			// how much of a wide shadow the sky fills back in
	Real m_shadowMapStrength;			// how dark a fully blocked pixel goes
	Bool m_contactShadows;					// "ContactShadows": the soft patch under a structure's footprint
	Real m_shadowMapWidest;				// how far the filter may open, in texels
	Bool m_particleGroundBounce;	// "-particlebounce": terrain collision on for every particle system
	Real m_smokeThickness;				// "-smoke": how much longer and thicker every smoke system runs, 0 for shipped behaviour, below 0 the Smoke option's Off
	Int  m_particleCapOverride;		// "-particlecap": stand in for the options slider's MaxParticleCount, 0 to use it
	Int  m_gpuParticleCapacity;		// spawn-record slots in the Direct3D 11 particle ring, the detail preset's GpuParticleCapacity; 0 keeps every particle on the CPU
	Int  m_gpuParticleCapacityOverride;	// "-gpuparticles": stand in for the preset's ring for one run, -1 to use it
	Bool m_gpuParticleCheck;			// "-gpuparticlecheck": run the CPU path beside the GPU one and log the closed form's largest error
	Int  m_textureReductionFactor;	//how much to cut texture resolution: 2 is half, 3 is quarter, etc.
	Bool m_enableBehindBuildingMarkers;
	Real m_waterPositionX;
	Real m_waterPositionY;
	Real m_waterPositionZ;
	Real m_waterExtentX;	
	Real m_waterExtentY;
	Int	m_waterType;
	Bool m_showSoftWaterEdge;
	Bool m_usingWaterTrackEditor;
	Bool m_isWorldBuilder;

	Int m_featherWater;

	// these are for WATER_TYPE_3 vertex animated water
	enum { MAX_WATER_GRID_SETTINGS = 4 };
	AsciiString m_vertexWaterAvailableMaps[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterHeightClampLow[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterHeightClampHi[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterAngle[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterXPosition[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterYPosition[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterZPosition[ MAX_WATER_GRID_SETTINGS ];
	Int m_vertexWaterXGridCells[ MAX_WATER_GRID_SETTINGS ];
	Int m_vertexWaterYGridCells[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterGridSize[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterAttenuationA[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterAttenuationB[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterAttenuationC[ MAX_WATER_GRID_SETTINGS ];
	Real m_vertexWaterAttenuationRange[ MAX_WATER_GRID_SETTINGS ];

	Real m_downwindAngle;
	Real m_skyBoxPositionZ;
	Real m_drawSkyBox;
	Real m_skyBoxScale;
	Real m_cameraPitch;
	Real m_cameraYaw;
	Real m_cameraHeight;
	Real m_maxCameraHeight;
	Real m_minCameraHeight;
	Real m_terrainHeightAtEdgeOfMap;
	Real m_unitDamagedThresh;
	Real m_unitReallyDamagedThresh;
	Real m_groundStiffness;
	Real m_structureStiffness;
	AccelerationPerFrame m_gravity;	// acceleration due to gravity, in dist/frame^2
	Real m_stealthFriendlyOpacity;
	DurationFrames m_defaultOcclusionDelay;	///<time to delay building occlusion after object is created.

	Bool m_preloadEverything;			///< Preload everything, everywhere (for debugging only)
	Bool m_preloadReport;					///< dump a log of all W3D assets that are being preloaded.

	Real m_partitionCellSize;

	// read from retail GameData.ini and used by nothing: the rounds and seats are drawn under the
	// health bar (Drawable::loadPips). Kept so that INI still parses.
	Coord3D m_ammoPipWorldOffset;
	Coord3D m_containerPipWorldOffset;
	Coord2D m_ammoPipScreenOffset;
	Coord2D m_containerPipScreenOffset;
	Real m_ammoPipScaleFactor;
	Real m_containerPipScaleFactor;

	DurationFrames m_historicDamageLimit;

	//Settings for terrain tracks left by vehicles with treads or wheels
	Int m_maxTerrainTracks; ///<maximum number of objects allowed to generate tracks.
	Int m_maxTankTrackEdges;	///<maximum length of tank track
	Int m_maxTankTrackOpaqueEdges;	///<maximum length of tank track before it starts fading.
	Int m_maxTankTrackFadeDelay;	///<maximum amount of time a tank track segment remains visible.
	
	AsciiString m_levelGainAnimationName; ///< The animation to play when a level is gained.
	Real m_levelGainAnimationDisplayTimeInSeconds;		///< time to play animation for
	Real m_levelGainAnimationZRisePerSecond;					///< rise animation up while playing

	AsciiString m_getHealedAnimationName; ///< The animation to play when emergency repair does its thing.
	Real m_getHealedAnimationDisplayTimeInSeconds;		///< time to play animation for
	Real m_getHealedAnimationZRisePerSecond;					///< rise animation up while playing

	TimeOfDay	m_timeOfDay;
	Weather m_weather;
	Bool m_makeTrackMarks;
	Bool m_hideGarrisonFlags;
	Bool m_forceModelsToFollowTimeOfDay;
	Bool m_forceModelsToFollowWeather;

	TerrainLighting	m_terrainLighting[TIME_OF_DAY_COUNT][MAX_GLOBAL_LIGHTS];
	TerrainLighting	m_terrainObjectsLighting[TIME_OF_DAY_COUNT][MAX_GLOBAL_LIGHTS];

	//Settings for each global light
	RGBColor m_terrainAmbient[MAX_GLOBAL_LIGHTS];
	RGBColor m_terrainDiffuse[MAX_GLOBAL_LIGHTS];
	Coord3D m_terrainLightPos[MAX_GLOBAL_LIGHTS];

	Real m_infantryLightScale[TIME_OF_DAY_COUNT];
	Real m_scriptOverrideInfantryLightScale;

	Real m_soloPlayerHealthBonusForDifficulty[PLAYERTYPE_COUNT][DIFFICULTY_COUNT];

	Int m_maxVisibleTranslucentObjects;
	Int m_maxVisibleOccluderObjects;
	Int m_maxVisibleOccludeeObjects;
	Int m_maxVisibleNonOccluderOrOccludeeObjects;
	Real m_occludedLuminanceScale;

	Int m_numGlobalLights;	//number of active global lights
	Int m_maxRoadSegments;
	Int m_maxRoadVertex;
	Int m_maxRoadIndex;
	Int m_maxRoadTypes;

	Bool m_audioOn;
	Bool m_musicOn;
	Bool m_soundsOn;
	Bool m_sounds3DOn;
	Bool m_speechOn;
	Bool m_videoOn;
	Bool m_disableCameraMovement;

	Bool m_useFX;									///< If false, don't render effects
	Bool m_showClientPhysics;
	Bool m_showTerrainNormals;

	UnsignedInt m_noDraw;					///< Used to disable drawing, to profile game logic code.
	AIDebugOptions m_debugAI;			///< Used to display AI debug information
	Bool m_debugSupplyCenterPlacement; ///< Dumps to log everywhere it thinks about placing a supply center
	Bool m_debugAIObstacles;			///< Used to display AI obstacle debug information
	Bool m_showObjectHealth;			///< debug display object health
	Int m_healthBarMode;					///< HealthBarModeType: which units wear a bar at all
	Int m_healthBarColors;				///< 0 the green-to-red health ramp, 1 the owner's player colour (client only)
	Int m_hudLayout;							///< "HudLayout": HUD_LAYOUT_CLASSIC, _RETAIL or _GRID (OptionsCatalog.h, client only)
	Int m_hudWidth;								///< "HudWidth": HUD_WIDTH_FULL, _21_9 or _16_9, the interface's centred area (client only)
	Int m_hotkeyScheme;						///< HOTKEY_SCHEME_CLASSIC or _GRID, set from m_hudLayout and m_gridKeys (hotkeySchemeFor, client only)
	Bool m_gridKeys;							///< "GridKeys": command buttons pressed by where they stand (OptionsCatalog.cpp, client only)
	Bool m_groupProduction;				///< "GroupProduction": units built into a hotkey squad, the group panel's tray and TEAM's (GroupPanel.cpp, client only)
	Int m_mouseStyle;							///< MOUSE_STYLE_CLASSIC or MOUSE_STYLE_REFORGED, set by -mouse only (client only, never GameLogic)
	Bool isClassicMouse() const { return m_mouseStyle == MOUSE_STYLE_CLASSIC; }
	/// EA's Alternate Mouse Setup for the mouse of this run: each mouse keeps its own box, so Classic's
	/// default (off, the left orders, as 1.04 shipped) and Reforged's (on, the right orders) never move
	/// each other
	Bool alternateMouse() const { return isClassicMouse() ? m_useAlternateMouse : m_useAlternateMouseReforged; }
	/// which button gives a click on the ground its order: the right under the Alternate Mouse Setup,
	/// where the left only selects, and the left without it
	Bool leftButtonOrders() const { return !alternateMouse(); }
	Bool rightButtonOrders() const { return !leftButtonOrders(); }
	Int m_playerColorScheme;			///< PlayerColorSchemeType: whose colour the client draws (client only)
	Int m_shownSkins;							///< "ShownSkins": whose skins the client draws (TankSkin.h, client only)
	Int m_textLanguage;						///< TextLanguageType: the translation GameText lays over the CSF, read once at startup (client only)
	Bool m_showOrderLines;				///< draw a line from each selected unit to where it is going, and its queue (client only)
	Bool m_builderLines;					///< "BuilderLines": the dashes from each dozer and worker to the building it goes to put up (client only)
	Bool m_aircraftAltitudeLine;	///< "AircraftAltitudeLine": a line from each aircraft in the air down to the ground under it (client only)
	Bool m_selectionOutlines;			///< "SelectionOutlines": the ring under each selected unit and the line round a selected building (client only)
	Bool m_unitContrast;					///< "UnitContrast": units' paint drawn with more colour and contrast than the ground's (Direct3D 11, client only)
	Bool m_scriptDebug;						///< Should we attempt to load the script debugger window (.DLL)
	Bool m_particleEdit;					///< Should we attempt to load the particle editor (.DLL)
	Bool m_displayDebug;					///< Used to display display debug info
	Bool m_winCursors;						///< Should we force use of windows cursors?
	Bool m_constantDebugUpdate;		///< should we update the debug stats constantly, vs every 2 seconds?
	Bool m_showTeamDot;						///< Shows the little colored team dot representing which team you are controlling.
	
#ifdef DUMP_PERF_STATS
	Bool m_dumpPerformanceStatistics;
  Bool  m_dumpStatsAtInterval;///< should I automatically dum stats every in N frames
  Int   m_statsInterval;       ///< if so, how many is N?
#endif
	
	Bool m_forceBenchmark;	///<forces running of CPU detection benchmark, even on known cpu's.

	Int m_fixedSeed;							///< fixed random seed for game logic (less than 0 to disable)

	Real m_particleScale;					///< Global size modifier for particle effects.

	AsciiString m_autoFireParticleSmallPrefix;
	AsciiString m_autoFireParticleSmallSystem;
	Int m_autoFireParticleSmallMax;
	AsciiString m_autoFireParticleMediumPrefix;
	AsciiString m_autoFireParticleMediumSystem;
	Int m_autoFireParticleMediumMax;
	AsciiString m_autoFireParticleLargePrefix;
	AsciiString m_autoFireParticleLargeSystem;
	Int m_autoFireParticleLargeMax;
	AsciiString m_autoSmokeParticleSmallPrefix;
	AsciiString m_autoSmokeParticleSmallSystem;
	Int m_autoSmokeParticleSmallMax;
	AsciiString m_autoSmokeParticleMediumPrefix;
	AsciiString m_autoSmokeParticleMediumSystem;
	Int m_autoSmokeParticleMediumMax;
	AsciiString m_autoSmokeParticleLargePrefix;
	AsciiString m_autoSmokeParticleLargeSystem;
	Int m_autoSmokeParticleLargeMax;
	AsciiString m_autoAflameParticlePrefix;
	AsciiString m_autoAflameParticleSystem;
	Int m_autoAflameParticleMax;

	// Latency insertion, packet loss for network debugging
	Int m_netMinPlayers;					///< Min players needed to start a net game

	UnsignedInt m_defaultIP;			///< preferred IP address for LAN
	UnsignedInt m_firewallBehavior;	///< Last detected firewall behavior
	Bool m_firewallSendDelay;			///< Use send delay for firewall connection negotiations
	UnsignedInt m_firewallPortOverride;	///< User-specified port to be used
	Short m_firewallPortAllocationDelta; ///< the port allocation delta last detected.

	Int m_baseValuePerSupplyBox;
	Real m_BuildSpeed;
	Real m_MinDistFromEdgeOfMapForBuild;
	Real m_SupplyBuildBorder;
	Real m_allowedHeightVariationForBuilding;  ///< how "flat" is still flat enough to build on
	Real m_MinLowEnergyProductionSpeed;
	Real m_MaxLowEnergyProductionSpeed;
	Real m_LowEnergyPenaltyModifier;
	Real m_MultipleFactory;
	Real m_RefundPercent;

	Real m_commandCenterHealRange;		///< radius in which close by ally things are healed
	Real m_commandCenterHealAmount;   ///< health per logic frame close by things are healed
	Int m_maxLineBuildObjects;				///< line style builds can be no longer than this
	Int m_maxTunnelCapacity;					///< Max people in Player's tunnel network
	Real m_horizontalScrollSpeedFactor;	///< Factor applied to the game screen scrolling speed.
	Real m_verticalScrollSpeedFactor;		///< Seperated because of our aspect ratio
	Real m_scrollAmountCutoff;				///< Scroll speed to not adjust camera height
	Real m_cameraAdjustSpeed;					///< Rate at which we adjust camera height
	Bool m_enforceMaxCameraHeight;		///< Enfoce max camera height while scrolling?
	Bool m_useCameraConstraints;		///< constrain camera movement to the map and its configured margin
	Int m_cameraBoundaryMargin;		///< world units permitted beyond the map; 0 uses the original framing limit
	Bool m_edgeScrollInWindowedMode;	///< allow screen-edge scrolling while running in a window
	Bool m_gridBuildPlacement;			///< quantize structure placement to the pathfinder's build grid
	Bool m_snapBuildToNeighbour;		///< pull a structure flush against the edge of one already standing beside it
	Bool m_nudgeBuildPlacement;			///< slide a blocked structure to the nearest spot it does fit
	Int m_moneyPerMinute;				///< income every player gets once a minute regardless of supply lines; 0 = off
	Real m_buildPlacementOpacity;		///< how solid the structure riding the cursor is drawn, 0..1
	Bool m_buildPlacementShadows;		///< whether that structure casts a shadow while it rides the cursor
	Bool m_zoomToCursor;				///< the mouse wheel zooms toward whatever the cursor is over
	Int m_zoomSpeed;					///< "ZoomSpeed" in Options.ini: percent of the height one wheel notch moves the camera; 100 is the game's own
	Bool m_isometricCamera;				///< the tactical view from far off down a narrow cone, near enough orthographic
	Bool m_cameraShake;						///< "CameraShake": blasts and scripts may shake the view (client only)
	Bool m_screenFlashes;					///< "ScreenFlashes": a map script may flash the screen white, its lightning (client only)
	Int m_dragTolerance;				///< pixels the pointer may travel with a button held before the press is a drag; replaces Mouse.ini's DragTolerance
	Bool m_formationDrag;				///< with the move, attack move or guard key armed, a left drag spreads the selection along the line drawn
	Int m_evacuateOrder;				///< "EvacuateOrder": EVACUATE_* (OptionsCatalog.h), whether a transport's Evacuate asks for a spot; client only
	Bool m_buildWithoutWorker;			///< with nothing selected the command bar shows a builder's buildings; off, an empty bar as 1.04 had it
	Bool m_chromaLighting;				///< put the state of the match on Razer hardware
	Int m_menuTransitionSpeed;			///< percent of the authored speed the menus slide and fade at; 100 = as drawn
	Int m_textureFilterMode;			///< 0 bilinear, 1 trilinear, 2 anisotropic
	Int m_anisotropyLevel;				///< samples anisotropic filtering may take; 0 = whatever the card offers
	Int m_renderScale;						///< percent of the screen's width and height the world is drawn at, 50 to 100
	Int m_upscaler;								///< how a render scale below 100 comes up to the screen: UPSCALER_BILINEAR, UPSCALER_EASU or UPSCALER_DLSS
	Int m_sharpening;							///< the post chain's sharpen in hundredths, 0 to 100; 35 is what it always was
	Int m_lightBounces;				///< 0 off, 1 to 8: surfaces a Ray Traced level's bounce light path may strike
	Int m_depthOfField;				///< DEPTH_OF_FIELD_OFF, _CINEMATIC or _TILT_SHIFT, on Direct3D 11
	Bool m_rayDenoiser;				///< the bounce light filtered by edges and upsampled by depth, at the Ray Traced level
	Int m_tracedLightResolution;	///< 25 to 100, hundredths of the screen the Ray Traced level's light and occlusion rays are cast at
	Int m_sunSize;								///< the sun's disc in tenths of a degree, 5 to 50: how fast a Ray Traced shadow's edge spreads
	Int m_lowLatency;							///< 0 off, 1 on, 2 on with Reflex's boost: NVIDIA Reflex or AMD Anti-Lag 2 on Direct3D 11
	Bool m_frameGeneration;				///< a picture shown between every two the world draws, from the motion vectors, on Direct3D 11
	Int m_graphicsApi;						///< GRAPHICS_API_D3D11 or GRAPHICS_API_D3D9, read once as the device is made
	Bool m_showNetBox;					///< the player's own switch for the top right info strip (InGameUI::drawHudOverlay)
	Int m_incomeReadout;				///< "IncomeReadout": INCOME_READOUT_OFF, _PER_SECOND or _PER_MINUTE beside the bar's money (InGameUI::update); client only
	Int m_minimapSize;					///< percent of its own size the radar is drawn at, growing up from the bar's corner (ControlBar::fitRadarToMap); 100 = as the bar has it
	Bool m_showEmptyBuildingPips;		///< the row of empty slots over a building nobody is in
	Bool m_showAllyViews;					///< network games: send this cursor and camera to allies and draw theirs on the minimap (AllyViews.cpp); client only
	UnsignedInt m_mutedNotes;			///< a bit per MatchNote the match feed leaves out (MatchMessages.cpp); client only
	UnsignedInt m_mutedPings;			///< a bit per SignalKind that arrives without its sound (InGameUI::announceSignal); client only
	Bool m_hitFlash;					///< a struck unit or building lights up for a blink (Drawable::updateDrawable); client only, logic never reads it
	Bool m_damageNumbers;			///< the damage a hit did rises over the unit as a red figure (Drawable::updateDrawable); client only, logic never reads it
	Bool m_classicTargetMarkers;	///< "TargetMarkers" 1: EA's targeting circles under the Reforged look, and no marker sheet loaded (InGameUI::groundMarkersOn); client only
	Int m_productionBadge;			///< "ProductionBadge": PRODUCTION_BADGE_* (OptionsCatalog.h), the badge over a building that is building (Drawable::drawProductionBadge); client only
	Bool m_idleWorkerCamera;		///< the idle worker key and buttons centre the camera on the worker on every layout (InGameUI::selectNextIdleWorker); client only
	Bool m_workersReturnToSupply;		///< a worker that finishes a build job goes back to the dock it left
	Bool m_archiveReplays;					///< keep a timestamped copy of every replay, instead of only the last one
	Int m_bloomIntensity;				///< Glow strength in percent, 0 = off; the renderer derives the rest
	Bool m_buildMapCache;
	AsciiString m_initialFile;				///< If this is specified, load a specific map/replay from the command-line
	AsciiString m_initialCampaign;		///< -campaign <campaign> <mission>: start that campaign mission as the menu would (GameEngine::init)
	AsciiString m_initialMission;
	AsciiString m_pendingFile;				///< If this is specified, use this map at the next game start
	Int m_autoSkirmishPlayers;				///< -autoskirmish <n>: start an n player skirmish straight from the command line (0 = off)
	Int m_autoSkirmishAIState;				///< SlotState the AI slots of an auto-started skirmish get (-aidiff)
	Bool m_autoSkirmishObserver;			///< -observer: the local slot of an auto-started skirmish watches instead of playing
	Bool m_headless;							///< -headless: never draw a frame, never pace the logic tick, quit when the match ends
	Bool m_turbo;									///< -turbo: draw, but run one logic frame a pass instead of pacing it to the wall clock
	Int m_autoSkirmishAIStateOdd;		///< -aidiff2 <name>: rung for the odd-numbered slots (0 = same as -aidiff)
	Int m_autoSkirmishRating;				///< -airating <r>: every AI slot's rating in hundredths, the rung its nearest; over -aidiff (AI_RATING_NONE = off; negative is a rating)
	Int m_autoSkirmishRatingOdd;		///< -airating2 <r>: the odd-numbered slots' rating in hundredths, over -aidiff2 (AI_RATING_NONE = same as -airating)
	Int m_noTacticsSlotParity;			///< -notactics even|odd: those slots of a skirmish fight without Hard's unit tactics; -1 none
	Int m_aiKnobsOffParity;				///< -aiknobsoff even|odd|all <names>: those slots of a skirmish play with these profile knobs off; -1 none, 2 all
	Int m_aiKnobsOffMask;					///< ... which knobs: AIKNOB_* bits
	Int m_aiKnobsOffMask2;				///< ... and AIKNOB2_* bits
	Int m_autoSkirmishTeams;				///< -teams <n>: split the auto-skirmish slots into n allied teams (0 or 1 = free-for-all)
	Int m_peaceTime;								///< -peacetime <n>: the lobby's peace time, in minutes, for an -autoskirmish run
	Bool m_unitLimit;								///< -unitlimit: the lobby's unit limit for an -autoskirmish run
	Int m_incomeSharing;						///< -incomesharing <n>: the lobby's income sharing, an IncomeSharing, for an -autoskirmish run
	Int m_techRespawn;							///< -techrespawn <n>: the lobby's tech building respawn, in minutes, for an -autoskirmish run
	Int m_supplyPileLimit;					///< -supplypilelimit <n>: the lobby's supply pile limit, in players a pile, for an -autoskirmish run
	Bool m_startShrouded;						///< -startshrouded: Hidden Map's black start for an -autoskirmish run, ground never seen stays black
	Bool m_dayNight;								///< -daynight: the lobby's day and night cycle for an -autoskirmish run; dead in a network game
	Int m_autoSkirmishGameSpeedPercent;	///< -gamespeed <percent>: the skirmish lobby's game speed for an -autoskirmish run, PLAYER_GAME_SPEED_PERCENT_DEFAULT unless asked
	Int m_superweapons;							///< -superweapons <n>: the lobby's superweapon rule, a SUPERWEAPONS_ mode, for an -autoskirmish run
	Int m_startingCash;							///< -startingcash <n>: the lobby's starting cash for an -autoskirmish run (0 = DefaultStartingCash)
	Int m_maxGameFrames;						///< -maxframes <n>: quit after n logic frames however the match is going (0 = no limit)
	Int m_screenShotFrame;					///< -screenshot <n>: save one picture when the run reaches logic frame n (0 = never)
	Int m_videoStartFrame;					///< -video <from> <to> [name]: the first logic frame recorded
	Int m_videoEndFrame;						///< -video: the last logic frame recorded (0 = no video)
	AsciiString m_videoName;				///< -video: the recording is Videos\<name>.mp4 next to the save games
	Int m_videoPictures;						///< -recordfps <n>: pictures recorded of each logic frame, n over LOGICFRAMES_PER_SECOND (1 = a picture a logic frame)
	Bool m_directorRecord;					///< -directorrecord [name]: the director films the whole match, split for two fights, and the run quits at its end
	Bool m_directorRadarOnly;				///< -radaronly: -directorrecord's film carries the radar in its corner and nothing else: no broadcast, no corner window
	AsciiString m_directorScoutFile;	///< -directorscout <file>: -directorrecord's first pass, headless, writes the match's fights and special powers here
	AsciiString m_directorTimelineFile;	///< -directortimeline <file>: what the first pass wrote, which the filming pass reads to arrive before each fight
	AsciiString m_directorReplaysFile;	///< -directorreplays <file>: -directorrecord's third pass, the film's missed moments (its .replays) recorded again as instant replays
	Int m_wavStartFrame;						///< -wav <from> <to> [name]: the first logic frame of the sound recording
	Int m_wavEndFrame;							///< -wav: the last logic frame recorded (0 = no sound recording)
	AsciiString m_wavName;					///< -wav: the recording is Videos\<name>.wav next to the save games
	Int m_autoCameraSeconds;				///< -autocamera <n>: every n seconds, move the camera to wherever the fighting is (0 = off)
	Bool m_cameraLookSet;						///< -camera <x> <y>: point the camera at one map position once the match starts
	Coord2D m_cameraLook;						///< where -camera pointed it
	Int m_traceMoveID;							///< -tracemove [id]: log one movement line a frame for this object (0 = off, -1 = the first unit that gets blocked)
	Real m_slowFrameMS;							///< -slowframe <ms>: a logic frame over this long logs its own breakdown (default 20)
	Bool m_logicProfile;						///< -slowframe given: time every update module and script, log the module table every 600 frames
	Int m_drawDelayMS;							///< -drawdelay <ms>: sleep this long in every client pass, a slow graphics card on demand (0 = off)
	Int m_drawDelayJitterMS;				///< -drawdelay <ms> <jitter>: up to this much more, different every pass
	Bool m_showLanes;							///< -showlanes: draw every moving unit's route, the lane it was handed and the offset it kept
	Int m_uiDrill;								///< -uidrill <n>: every n frames, minimise the command bar and re-apply its scheme, logging where it landed (0 = off)
	Int m_resDrillFrame;					///< -resdrill <frame> [w] [h]: change the resolution at that logic frame, from inside a running match (0 = off)
	Int m_resDrillX;							///< the width -resdrill asks for (0 = the next mode the device offers)
	Int m_resDrillY;							///< the height -resdrill asks for
	Bool m_resDrillKeep;					///< -resdrillkeep: answer the confirmation with Ok and stay on the new mode
	Bool m_noRenderDevice;					///< -nodevice: run without a Direct3D device at all, for a machine whose session is locked
	Int m_controlPort;							///< -control [port]: listen for WebSocket commands on 127.0.0.1 (0 = off)
	AsciiString m_scenarioFile;			///< -scenario <name>: play Run/Scenarios/<name>.txt instead of leaving the match to a person or an AI (empty = off)
	AsciiString m_cinemaScript;			///< -cinema <name>: interface off, camera flown by Run/Cinema/<name>.txt (empty = off)
	Bool m_autoSkirmishTakeover;		///< -takeover: give every -autoskirmish slot a driverless human seat, so nothing thinks unless a scenario says so
	UnsignedInt m_autoSkirmishTakeoverSlots;	///< -takeover <slot>[,<slot>...]: one bit a seat that is driverless while the AI plays the rest; 0 for every seat
	AsciiString m_autoSkirmishSide[ MAX_PLAYER_COUNT ];	///< -side <slot> <faction>: name that slot's faction instead of drawing it from the seed
	Int m_autoSkirmishTeam[ MAX_PLAYER_COUNT ];	///< -team <slot> <n>: that slot's team, -1 for none; AUTO_SKIRMISH_TEAM_UNSET leaves it to -teams
	Int m_autoSkirmishHandicap[ MAX_PLAYER_COUNT ];	///< -handicap <slot> <percent>: that seat's lobby handicap, 100 for none; read only into the game slot
	AsciiString m_autoSkirmishSeatName[ MAX_PLAYER_COUNT ];	///< -seatname <slot> <name>: what that seat is called instead of its difficulty
	Int m_autoSkirmishSeatRating[ MAX_PLAYER_COUNT ];	///< -seatrating <slot> <r>: that AI seat's rating in hundredths, over -airating and -airating2 (AI_RATING_NONE = theirs)
	Int m_autoSkirmishPersona[ MAX_PLAYER_COUNT ];	///< -aipersona <slot> <name>: that AI seat's AIPersonality, -1 leaves it to the two below
	Int m_autoSkirmishPersonaOdd;		///< -aipersona2 <name>: the odd seats' personality, -1 for the same as every seat's
	Int m_autoSkirmishPersonaAll;		///< -aipersonaall <name>: every AI seat's personality (0, Normal, by default)
	Int autoSkirmishPersona( Int slot ) const		///< what the three switches above give that seat
	{
		if (m_autoSkirmishPersona[ slot ] >= 0)
			return m_autoSkirmishPersona[ slot ];
		return ((slot & 1) && m_autoSkirmishPersonaOdd >= 0) ? m_autoSkirmishPersonaOdd : m_autoSkirmishPersonaAll;
	}
	AsciiString m_netGameHosts;				///< -netgame <ip>[,<ip>...]: the slot list of a LAN game started from the command line (empty = off)
	Bool m_netGameStarted;						///< that -netgame passed its checks and StartAutomatedGame ran, so every seat has this command line
	Int m_netGameLocalSlot;						///< -netslot <n>: which of those addresses this copy of the game is
	Int m_netGameAISlots;							///< -netai <n>: that many AI seats after the addresses, at the -aidiff rung
	Int m_coopKind;										///< -coop / -coopchallenge: GameInfo::COOP_KIND_* of the -netgame match, 0 = an ordinary one
	AsciiString m_coopCampaign;				///< -coop's campaign name
	Int m_coopMission;								///< its 0-based mission
	Int m_coopDifficulty;							///< GameDifficulty 0..2
	Int m_coopGeneral;								///< -coopchallenge's general index
	AsciiString m_rejoinReplay;				///< -rejoin <file>: the -netgame match is already under way; play it from this replay a seat in it is writing, then join (empty = off)
	Int m_rejoinFromSlot;							///< -rejoinfrom <slot>: the same, with the replay sent by that seat over the network (-1 = off)
	Bool m_onlineAutoRejoin;						///< -onlinerejoin: press the online hub's Rejoin once its card offers a match
	AsciiString m_lanPlayerName;			///< -lanname <name>: the name this copy takes in the LAN lobby (empty = the one in the preferences)
	AsciiString m_relayHost;					///< -relay <host:port>: the LAN lobby and its games go through this UDP relay (empty = real LAN; Transport.cpp)
	UnsignedShort m_relayPort;				///< the port of it, 0 when -relay named none
	AsciiString m_onlineHost;					///< -online <host:port>: the online service to log in to (empty = none; GameNetwork/Online)
	UnsignedShort m_onlinePort;				///< the port of it, 0 when -online named none
	AsciiString m_onlineCAFile;				///< -onlineca <file>: PEM CA the service's certificate is checked against (empty = the Let's Encrypt roots)
	AsciiString m_mapSite;						///< -mapsite <address>: the site's signed list of maps, https (empty = none; MapDownloads.h)
	AsciiString m_mapSiteKey;					///< -mapkey <base64>: the ed25519 key that list is signed with
	AsciiString m_onlineUser;					///< -onlineuser <email>: log in with this account instead of the login screen's fields
	AsciiString m_onlinePass;					///< -onlinepass <password>: its password (a test switch: it shows in the process list)
	AsciiString m_onlineHostGame;			///< -onlinehost <name>: host a custom game of this name once in the lobby
	AsciiString m_onlineJoinGame;			///< -onlinejoin <name>: join the custom game of this name once it is listed
	AsciiString m_onlineSay;					///< -onlinesay <text>: say this in the lobby and again in the staging room
	AsciiString m_onlineParty;				///< -onlineparty <nick>: invite this friend to a Team vs AI party, then press Play vs AI once it is in
	AsciiString m_onlinePartyJoin;		///< -onlinepartyjoin <nick>: take this friend's party invite
	AsciiString m_onlineMap;					///< -onlinemap <map>: the map -onlinehost sets
	AsciiString m_onlineOptions;			///< -onlineoptions <list>: the staging room controls the -onlinehost host works (prorules,turbo,unitlimit,randommap)
	Int m_onlineStart;								///< -onlinestart [N]: the -onlinehost host starts the game at N players (0 = never, bare = 2)
	Bool m_quickMatchOnStart;					///< -quickmatch: go into the Quick Match queue once logged in
	Bool m_onlineLoginOnStart;				///< -onlinelogin: open the online login screen at startup, nothing filled in
	AsciiString m_testNotice;					///< -testNotice maintenance|info: the online notice banner with no server, for proof shots
	Bool m_lanLobbyOnStart;						///< -lanlobby: open the LAN lobby instead of stopping at the main menu
	Bool m_noMultiplayer;							///< -nomultiplayer: the launcher's Play past a waiting update; Multiplayer greyed, no -online/-netgame/-lanlobby
	Bool m_skirmishLobbyOnStart;			///< -skirmishlobby: open the skirmish staging room instead of stopping at the main menu
	Bool m_optionsMenuOnStart;				///< -optionsmenu: open the options screen over the main menu at startup
	Bool m_mapLight;								///< "MapLight": low sun (gold only under Classic lighting) and a still ground haze (Direct3D 11, client only)
	Bool m_teamGlow;								///< "TeamGlow": bright house colour glows (Direct3D 11, client only)
	Bool m_mapAwareWaveHeading;			///< "MapAwareWaveHeading": swells follow shores and channels (Reforged water, client only)
	Bool m_underwaterClarity;				///< "UnderwaterClarity": shallow shelves and ruins show through Reforged water (client only)
	Bool m_waterFoam;								///< "WaterFoam": foam, shore band and the sun's shadow on water (Direct3D 11, client only)
	// The "FoliageQuality" option's five steps (OptionsCatalog.h, FOLIAGE_QUALITY_*) set these four and
	// the fifth: each step adds one to those under it.  Client only, off under Classic graphics.
	Bool m_groundFoliage;						///< Low: grass tufts, shrubs, stones and litter on the ground, swaying in the wind
	Bool m_enhancedGrass;						///< Medium: terrain-matched 3D grass blades in place of the tufts
	Bool m_enhancedTrees;						///< High: canopy lighting and smoother leaf edges on the map's trees
	Bool m_leafLightingMotion;				///< High: light transmission, colour variation and flutter on leaves
	Bool m_lushFoliage;							///< Ultra: denser grass and bushes, flowering patches, green firs where no unit goes
	Bool m_fractalTrees;						///< "FractalTrees": the map's trees drawn as ten grown models a species instead of EA's one a kind (W3DTreeBuffer, client only; off under Classic graphics)
	Bool m_terrainRelief;						///< "TerrainRelief": the ground's tiles lit as relief made from themselves, and blended by it (Direct3D 11, client only; off under Classic graphics)
	Bool m_snowCover;								///< "SnowCover": snow lies in drifts on snowy ground, vehicles and soldiers press tracks through it and falling snow fills them (TerrainSnow; Direct3D 11, client only; off under Classic graphics)
	Bool m_ragdoll;									///< "Ragdoll": a dying soldier goes limp instead of playing his death animation (W3DRagdoll; client only, never read by the logic; off under Classic graphics)
	Bool m_keepWrecks;							///< "KeepWrecks": a vehicle's hulk and a building's ruin lie until driven through or built on (KeptWreck; Direct3D 11, client only; off under Classic graphics)
	Bool m_groundMarks;							///< "GroundMarks": craters, stains and longer treads that fade over minutes (Direct3D 11, client only)
	Bool m_firelight;								///< "Firelight": flames light the ground, walls and units around them (Direct3D 11, client only)
	Bool m_heatHaze;								///< "HeatHaze", "-heathaze": the air over fire, beams and exhausts shimmers (Direct3D 11, client only)
	Bool m_fullDetailAtDistance;		///< "FullDetailAtDistance": a model with levels of detail draws its full one at every distance (client only)
	Bool m_hemiAmbient;							///< "HemiAmbient": models take the ambient from the sky above and the ground below (Direct3D 11, client only)
	Bool m_ambientOcclusion;				///< "AmbientOcclusion": corners and the ground under what stands on it darken, half size in world units (Direct3D 11, client only)
	Int m_sunShafts;								///< "SunShafts": 0 off, 1 Soft, 2 Strong; light beams in the air and a glare toward the sun (Direct3D 11, client only)
	Bool m_weatherEffects;					///< "Weather": rain, blowing sand or snow by the map's ground, and a wind on trees and smoke (Direct3D 11, client only)
	Bool m_waterSplashes;						///< "WaterSplashes": a splash and rings where a blast or a falling body meets water (Direct3D 11, client only)
	Bool m_atmosphere;							///< "Atmosphere": the far ground fades toward the horizon and an empty frame takes a sky (Direct3D 11, client only)
	Bool m_structureCollapse;				///< "BuildingsBreakApart": a building breaks where it is hit and comes down in pieces (W3DFractureDraw); off, it swaps to its damaged and rubble models as in EA's game (client only)
	Bool m_internalHdr;							///< "InternalHdr": what passes white in the half float scene keeps its colour on the way to eight bits; no HDR monitor output (Direct3D 11, client only)

	Int m_maxParticleCount;						///< maximum number of particles that can exist
	Int m_maxFieldParticleCount;			///< maximum number of field-type particles that can exist (roughly)
	WeaponBonusSet* m_weaponBonusSet;
	Real m_healthBonus[LEVEL_COUNT];			///< global bonuses to health for veterancy.
	Real m_defaultStructureRubbleHeight;	///< for rubbled structures, compress height to this if none specified

	AsciiString m_shellMapName;				///< Holds the shell map name
	Bool m_shellMapOn;								///< User can set the shell map not to load
	Bool m_playIntro;									///< Flag to say if we're to play the intro or not
	Bool m_playSizzle;								///< Flag to say whether we play the sizzle movie after the logo movie.
	Bool m_afterIntro;								///< we need to tell the game our intro is done
	Bool m_allowExitOutOfMovies;			///< flag to allow exit out of movies only after the Intro has played
	Bool m_skipIntro;									///< "SkipIntro" in Options.ini: start at the main menu, no EA logo, no sizzle (GameEngine::init, client only)
	Bool m_skipCutscenes;							///< "SkipCutscenes" in Options.ini: no mission briefing movie, campaign end movie or script full-screen movie; client only
	Bool m_disableAIContent;						///< "DisableAIContent" in Options.ini: mute AI-generated mode announcers and fall back to classic faction portraits and drawn mode emblems; client only

	Bool m_loadScreenRender;						///< flag to disallow rendering of almost everything during a loadscreen

	Real m_keyboardScrollFactor;			///< Factor applied to game scrolling speed via keyboard scrolling
	Real m_keyboardDefaultScrollFactor;			///< Factor applied to game scrolling speed via keyboard scrolling
	
  Real m_musicVolumeFactor;         ///< Factor applied to loudness of music volume
  Real m_SFXVolumeFactor;           ///< Factor applied to loudness of SFX volume
  Real m_voiceVolumeFactor;         ///< Factor applied to loudness of voice volume
	Int m_ambientVolume;							///< "AmbientVolume" in Options.ini: percent for looping world ambience, in place of the effects slider
	Int m_announcerVolume;						///< "AnnouncerVolume" in Options.ini: percent for the game modes' announcers (ModeAnnouncer), 0 silent
	Int m_masterVolume;								///< "MasterVolume" in Options.ini: percent every other slider is multiplied by, music and speech included
	Bool m_dynamicMusic;							///< "DynamicMusic" in Options.ini: a skirmish's music follows the fight (MusicManager::update)
	Bool m_legacySound;								///< "LegacySound" in Options.ini: retail's mix, none of the v3.4 processing (MilesAudioManager::applyLegacySound)
	Bool m_muteInBackground;					///< "MuteInBackground" in Options.ini: silent while another window has the focus (WinMain's WM_ACTIVATE)
	Bool m_incomeSound;								///< "IncomeSound" in Options.ini: MiscAudio's MoneyDepositSound plays on a deposit (Money::deposit); sound only, never the money
  Bool m_3DSoundPref;               ///< Whether user wants to use 3DSound or not

	Bool m_animateWindows;						///< Should we animate window transitions?

	Bool m_incrementalAGPBuf;
	
	UnsignedInt m_iniCRC;							///< CRC of important INI files
	UnsignedInt m_exeCRC;							///< CRC of the executable
	void computeExeCRC( void );				///< m_exeCRC from the build fingerprint, the version and the two scb as they resolve now
	UnsignedInt m_baseExeCRC;					///< m_exeCRC before any -mod mounted: the build without its mods, for the LAN mod check

	BodyDamageType m_movementPenaltyDamageState;	///< at this body damage state, we have movement penalties

	Int m_groupSelectMinSelectSize;		// min number of units to treat as group select for audio feedback
	Real m_groupSelectVolumeBase;			// base volume for group select sound
	Real m_groupSelectVolumeIncrement;// increment to volume for selecting more units
	Int m_maxUnitSelectSounds;				// max number of select sounds to play per selection

	Real m_selectionFlashSaturationFactor; /// how colorful should the selection flash be? 0-4
	Bool m_selectionFlashHouseColor ;  /// skip the house color and just use white.

	Real m_cameraAudibleRadius;				///< If the camera is being used as the position of audio, then how far can we hear?
	Real m_groupMoveClickToGatherFactor; /** if you take all the selected units and calculate the smallest possible rectangle 
																			 that contains them all, and click within that, all the selected units will break 
																			 formation and gather at the point the user clicked (if the value is 1.0). If it's 0.0,
																			 units will always keep their formation. If it's <1.0, then the user must click a 
																			 smaller area within the rectangle to order the gather. */

	Int m_antiAliasBoxValue;          ///< value of selected antialias from combo box in options menu
	Bool m_languageFilterPref;        ///< Bool if user wants to filter language
	Bool m_loadScreenDemo;						///< Bool if true, run the loadscreen demo movie
	Bool m_disableRender;							///< if true, no rendering!

	Bool m_saveCameraInReplay;
	Bool m_useCameraInReplay;

	Real m_shakeSubtleIntensity;			///< Intensity for shaking a camera with SHAKE_SUBTLE
	Real m_shakeNormalIntensity;			///< Intensity for shaking a camera with SHAKE_NORMAL
	Real m_shakeStrongIntensity;			///< Intensity for shaking a camera with SHAKE_STRONG
	Real m_shakeSevereIntensity;			///< Intensity for shaking a camera with SHAKE_SEVERE
	Real m_shakeCineExtremeIntensity; ///< Intensity for shaking a camera with SHAKE_CINE_EXTREME
	Real m_shakeCineInsaneIntensity;  ///< Intensity for shaking a camera with SHAKE_CINE_INSANE
	Real m_maxShakeIntensity;					///< The maximum shake intensity we can have
	Real m_maxShakeRange;							///< The maximum shake range we can have

	Real m_sellPercentage;						///< when objects are sold, you get this much of the cost it would take to build it back
	Real m_baseRegenHealthPercentPerSecond;	///< auto healing for bases
	DurationFrames m_baseRegenDelay;			///< delay in frames we must be damage free before we can auto heal

#ifdef ALLOW_SURRENDER
	Real m_prisonBountyMultiplier;		///< the cost of the unit is multiplied by this and given to the player when prisoners are returned to the a prison with KINDOF_COLLECTS_PRISON_BOUNTY
	Color m_prisonBountyTextColor;		///< color of the text that displays the money acquired at the prison
#endif

	Color m_hotKeyTextColor;					///< standard color for all hotkeys.

  //THis is put on ice until later - M Lorenzen
  //	Int m_cheaterHasBeenSpiedIfMyLowestBitIsTrue; ///< says it all.. this lives near other "colors" cause it is masquerading as one
	
	AsciiString m_specialPowerViewObjectName;	///< Created when certain special powers are fired so players can watch.

	std::vector<AsciiString> m_standardPublicBones;

	Real m_standardMinefieldDensity;
	Real m_standardMinefieldDistance;

	
	Bool  m_showMetrics;								///< whether or not to show the metrics.
	Money m_defaultStartingCash;				///< The amount of cash a player starts with by default.

	/* Peace time, the lobby option.  The radius is measured from a command center's centre and the
		 damage is dealt once a second to every enemy unit inside it, so 250 kills a Crusader in about
		 four seconds - long enough to reverse out of, short enough that scouting a base under the
		 truce costs the scout. */
	Real m_peaceTimeBaseRadius;					///< how far an enemy command center's ground burns during peace time
	Real m_peaceTimeBaseDamage;					///< damage per second dealt inside that radius


	Bool m_debugShowGraphicalFramerate;		///< Whether or not to show the graphical framerate bar.

	Int m_powerBarBase;										///< Logrithmic base for the power bar scale
	Real m_powerBarIntervals;							///< how many logrithmic intervals the width will be divided into
	Int m_powerBarYellowRange;						///< Red if consumption exceeds production, yellow if consumption this close but under, green if further under
	Real m_displayGamma;									///<display gamma that's adjusted with "brightness" control on options screen.

	DurationFrames m_unlookPersistDuration;	///< How long after unlook until the sighting info executes the undo

	Bool m_shouldUpdateTGAToDDS;					///< Should we attempt to update old TGAs to DDS stuff on loadup?
  
	UnsignedInt m_doubleClickTimeMS;	///< What is the maximum amount of time that can seperate two clicks in order
																		///< for us to generate a double click message?

	RGBColor m_shroudColor;						///< What color should the shroud be?  Remember, this is a lighting multiply, not an add
	UnsignedByte m_clearAlpha;				///< 255 means perfect visibility
	UnsignedByte m_fogAlpha;					///< 127 means fog is half as obscuring as shroud
	UnsignedByte m_shroudAlpha;				///< 0 makes this opaque, but they may get fancy

	// network timing values.
	UnsignedInt m_networkFPSHistoryLength;		      	///< The number of fps history entries
	UnsignedInt m_networkLatencyHistoryLength;      	///< The number of ping history entries.
	UnsignedInt m_networkCushionHistoryLength;      	///< The number of cushion values to keep.
	UnsignedInt m_networkRunAheadMetricsTime;	      	///< The number of miliseconds between run ahead metrics things
	UnsignedInt m_networkKeepAliveDelay;			      	///< The number of seconds between when the connections to each player send a keep-alive packet.
	UnsignedInt m_networkRunAheadSlack;				      	///< The amount of slack in the run ahead value. This is the percentage of the calculated run ahead that is added.
	UnsignedInt m_networkDisconnectTime;			      	///< The number of milliseconds between when the game gets stuck on a frame for a network stall and when the disconnect dialog comes up.
	UnsignedInt m_networkPlayerSilenceTime;		      	///< The number of milliseconds we can go without hearing anything at all from a player before a stall is treated as a disconnect rather than a slow game.
	UnsignedInt m_networkStallCeilingTime;		      	///< The number of milliseconds a stall can last with everyone still talking before we bring up the disconnect screen anyway.
	UnsignedInt m_networkPlayerTimeoutTime;		      	///< The number of milliseconds between when a player's last keep alive command was recieved and when they are considered disconnected from the game.
	UnsignedInt m_networkSilentPlayerDropTime;	      	///< The number of milliseconds a player can go without sending anything before the disconnect screen drops them; replaces m_networkPlayerTimeoutTime there.
	UnsignedInt	m_networkDisconnectScreenNotifyTime;  ///< The number of milliseconds between when the disconnect screen comes up and when the other players are notified that we are on the disconnect screen.
	
	Real				m_keyboardCameraRotateSpeed;    ///< How fast the camera rotates when rotated via keyboard controls.
  Int					m_playStats;									///< Int whether we want to log play stats or not, if <= 0 then we don't log

#if defined(_DEBUG) || defined(_INTERNAL) || defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	Bool m_specialPowerUsesDelay ;
#endif
  Bool m_TiVOFastMode;            ///< When true, the client speeds up the framerate... set by HOTKEY!

	/* Synthetic link conditions - the transport can hold incoming packets back and throw some of
		 them away, so a slow or lossy line can be reproduced on one machine.  These lived in the
		 debug-only block below, and this fork only ever ships Release, so the switch they drive did
		 not exist in any build anyone could run.  All five default to off. */
	Int m_latencyAverage;					///< Average latency to insert, in milliseconds
	Int m_latencyAmplitude;				///< Amplitude of the sinusoidal modulation of that latency, in milliseconds
	Int m_latencyPeriod;					///< Period of that modulation, in milliseconds; 0 means no modulation
	Int m_latencyNoise;						///< Max amplitude of the jitter thrown on top, in milliseconds
	Int m_packetLoss;							///< Percent of incoming packets to drop
  


#if defined(_DEBUG) || defined(_INTERNAL)
	Bool m_wireframe;
	Bool m_stateMachineDebug;
	Bool m_shroudOn;
	Bool m_fogOfWarOn;
	Bool m_jabberOn;
	Bool m_munkeeOn;
	Bool m_allowUnselectableSelection;			///< Are we allowed to select things that are unselectable?
	Bool m_disableCameraFade;								///< if true, script commands affecting camera are disabled
	Bool m_disableScriptedInputDisabling;		///< if true, script commands can't disable input
	Bool m_disableMilitaryCaption;					///< if true, military briefings go fast
	Int m_benchmarkTimer;										///< how long to play the game in benchmark mode?
  Bool m_checkForLeaks;
	Bool m_vTune;
	Bool m_debugCamera;						///< Used to display Camera debug information
	Bool m_debugVisibility;						///< Should we actively debug the visibility
	Int m_debugVisibilityTileCount;		///< How many tiles we should show when debugging visibility
	Real m_debugVisibilityTileWidth;	///< How wide should these tiles be?
	Int m_debugVisibilityTileDuration;	///< How long should these tiles stay around, in frames?
	Bool m_debugThreatMap;						///< Should we actively debug the threat map
	UnsignedInt m_maxDebugThreat;			///< This value (and any values greater) will appear full RED.
	Int m_debugThreatMapTileDuration;	///< How long should these tiles stay around, in frames?
	Bool m_debugCashValueMap;					///< Should we actively debug the threat map
	UnsignedInt m_maxDebugValue;			///< This value (and any values greater) will appear full GREEN.
	Int m_debugCashValueMapTileDuration;	///< How long should these tiles stay around, in frames?
	RGBColor m_debugVisibilityTargettableColor;	///< What color should the targettable cells be?
	RGBColor m_debugVisibilityDeshroudColor;			///< What color should the deshrouding cells be?
	RGBColor m_debugVisibilityGapColor;					///< What color should the gap generator cells be?
	Bool m_debugProjectilePath;						///< Should we actively debug the bezier paths on projectiles
	Real m_debugProjectileTileWidth;			///< How wide should these tiles be?
	Int m_debugProjectileTileDuration;		///< How long should these tiles stay around, in frames?
	RGBColor m_debugProjectileTileColor;	///< What color should these tiles be?
	Bool m_debugIgnoreAsserts;						///< Ignore all asserts.
	Bool m_debugIgnoreStackTrace;					///< No stacktraces for asserts.
	Bool m_showCollisionExtents;	///< Used to display collision extents
  Bool m_showAudioLocations;    ///< Used to display audio markers and ambient sound radii
	Bool m_saveStats;
	Bool m_saveAllStats;
	Bool m_useLocalMOTD;
	AsciiString m_baseStatsDir;
	AsciiString m_MOTDPath;
	Bool m_extraLogging;					///< More expensive debug logging to catch crashes.
#endif

	Bool				m_isBreakableMovie;							///< if we enter a breakable movie, set this flag
	Bool				m_breakTheMovie;								///< The user has hit escape!
	std::vector<AsciiString> m_mods;	///< every -mod in command-line order, later wins: a folder ends in '\', anything else is a .big
	AsciiString m_modName;	///< UTF-8, each mod's "<name> <version>" from its mod.json (else the folder or archive name), joined by ", " in m_mods order; empty without -mod
	std::vector<AsciiString> m_modNames;	///< UTF-8, each mod's mod.json "name" (else the folder or archive name), in m_mods order
	std::vector<Bool> m_modIsPatch;	///< -modpatch: TRUE for each m_mods entry given as a patch; with no full -mod the patches stack as plain mods
	std::vector< std::vector<AsciiString> > m_modPatches;	///< -modfactions: the -modpatch folders over each m_mods[n], later wins
	std::vector<AsciiString> m_retailPatches;	///< -modfactions: the -modpatch folders given before any -mod, over retail's files
	Bool m_modFactions;	///< any full -mod given: every mod's factions load beside retail's under "M<n>~" names (ModNamespace).  "-modfactions" in a comment is this; the switch is gone

	//-allAdvice feature
	//Bool m_allAdvice;


	// the trailing '\' is included!
  const AsciiString &getPath_UserData() const { return m_userDataDir; }

private:

	static const FieldParse s_GlobalDataFieldParseTable[];

	// this is private, since we read the info from Windows and cache it for
	// future use. No one is allowed to change it, ever. (srj)
	AsciiString m_userDataDir;
	
	static GlobalData *m_theOriginal;		///< the original global data instance (no overrides)
	GlobalData *m_next;									///< next instance (for overrides)
	GlobalData *newOverride( void );		/** create a new override, copy data from previous
																			override, and return it */


	GlobalData(const GlobalData& that) { DEBUG_CRASH(("unimplemented")); }
	GlobalData& operator=(const GlobalData& that) { DEBUG_CRASH(("unimplemented")); return *this; }

};

// singleton
extern GlobalData* TheWritableGlobalData;

#define TheGlobalData ((const GlobalData*)TheWritableGlobalData)

/** Derive m_windowed - and, for borderless, the resolution and edge scrolling - from m_windowMode.
	*
	* Anything that writes m_windowMode calls this afterwards: the preferences pass, and every command
	* line switch that picks a mode.  Keeping the derivation in one place is what stops -borderless and
	* a borderless Options.ini from disagreeing about what borderless entails. */
extern void applyWindowMode( void );

/** The Reforged lighting style applied to one time of day's lights, in place: the first light is
	* the sun, the other two the map's fills.  Derived from the values the map gave, so a dusk map
	* stays a dusk map; WorldHeightMap calls it on the tables it has just read, which is why it can
	* never be applied twice to the same numbers. */
extern void reforgeLighting( GlobalData::TerrainLighting lights[MAX_GLOBAL_LIGHTS] );

/** The Reforged style's moon, for a map's Night lights only, after reforgeLighting: a cool blue key
	* from a moon at most REFORGED_MOON_SINE high and a blue sky ambient, each raised to a floor where
	* the map's own is dimmer, so a night map reads under moonlight instead of near black. */
extern void reforgeMoonlight( GlobalData::TerrainLighting lights[MAX_GLOBAL_LIGHTS] );

/** The Warm Light option's sun (MapLight), on one time of day's first light: lowered to a late
	* afternoon angle and brightened to match, the ambient a little bluer, and the sun gold only when
	* goldSun is set (Classic lighting; the Reforged style keeps the sun's own colour). */
extern void warmLightSun( GlobalData::TerrainLighting &sun, Bool goldSun );

#endif

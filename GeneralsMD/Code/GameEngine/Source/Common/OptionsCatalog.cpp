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
// Modified 2026 by İlyas Akın for the macOS/Linux port; see NOTICE.md and the git history.

// OptionsCatalog.cpp
//
// The table described in OptionsCatalog.h, and the four passes over it.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/OptionsCatalog.h"
#include "Common/AudioAffect.h"
#include "Common/CpuClusters.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/GameLOD.h"
#include "Common/GlobalData.h"
#include "Common/UserPreferences.h"
#include "GameClient/InGameUI.h"
#include "GameClient/MatchMessages.h"
#include "GameClient/Mouse.h"
#include "GameClient/PlayerColorScheme.h"
#include "GameClient/View.h"
#include "GameLogic/GameLogic.h"

//-----------------------------------------------------------------------------
// The accessors.  Each is two lines and exists only because a member pointer cannot span Bool and
// Int fields without a cast, and a cast through a struct offset is the kind of thing that keeps
// working right up until somebody reorders GlobalData.
//-----------------------------------------------------------------------------

#define OPTION_BOOL_ACCESSORS( field )																												\
	static Int get_##field( void ) { return TheGlobalData->field ? 1 : 0; }											\
	static void set_##field( Int value ) { TheWritableGlobalData->field = (value != 0); }

#define OPTION_INT_ACCESSORS( field )																													\
	static Int get_##field( void ) { return TheGlobalData->field; }															\
	static void set_##field( Int value ) { TheWritableGlobalData->field = value; }

static Int get_m_cameraBoundaryMargin( void ) { return TheGlobalData->m_cameraBoundaryMargin; }
static void set_m_cameraBoundaryMargin( Int value )
{
	TheWritableGlobalData->m_cameraBoundaryMargin = value;
	if (TheTacticalView)
	{
		TheTacticalView->forceCameraConstraintRecalc();
		TheTacticalView->forceRedraw();
	}
}
OPTION_BOOL_ACCESSORS( m_edgeScrollInWindowedMode )
OPTION_BOOL_ACCESSORS( m_gridBuildPlacement )
OPTION_BOOL_ACCESSORS( m_snapBuildToNeighbour )
OPTION_BOOL_ACCESSORS( m_nudgeBuildPlacement )
OPTION_BOOL_ACCESSORS( m_zoomToCursor )
OPTION_INT_ACCESSORS( m_zoomSpeed )
OPTION_INT_ACCESSORS( m_touchDragSpeed )
OPTION_INT_ACCESSORS( m_announcerVolume )	// ModeAnnouncer reads it as each line starts
OPTION_BOOL_ACCESSORS( m_isometricCamera )
OPTION_BOOL_ACCESSORS( m_cameraShake )
OPTION_BOOL_ACCESSORS( m_screenFlashes )
OPTION_BOOL_ACCESSORS( m_startAtMaxZoom )

// This catalog loads before there is a mouse, so the value waits in GlobalData and Mouse::parseIni
// takes it from there.  The menu changes it with the mouse up, which is the branch below.
static Int get_m_dragTolerance( void ) { return TheGlobalData->m_dragTolerance; }
static void set_m_dragTolerance( Int value )
{
	TheWritableGlobalData->m_dragTolerance = value;
	if (TheMouse)
		TheMouse->m_dragTolerance = (UnsignedInt)value;
}
// The catalog loads before there is an audio manager, which takes the value from GlobalData in its
// init; the menu's Accept pushes it in from here.
static Int get_m_ambientVolume( void ) { return TheGlobalData->m_ambientVolume; }
static void set_m_ambientVolume( Int value )
{
	TheWritableGlobalData->m_ambientVolume = value;
	if (TheAudio)
		TheAudio->setVolume( value / 100.0f, (AudioAffect)(AudioAffect_Ambient | AudioAffect_SystemSetting) );
}
static Int get_m_masterVolume( void ) { return TheGlobalData->m_masterVolume; }
static void set_m_masterVolume( Int value )
{
	TheWritableGlobalData->m_masterVolume = value;
	if (TheAudio)
		TheAudio->setVolume( value / 100.0f, (AudioAffect)(AudioAffect_Master | AudioAffect_SystemSetting) );
}
OPTION_BOOL_ACCESSORS( m_dynamicMusic )
OPTION_BOOL_ACCESSORS( m_legacySound )
OPTION_BOOL_ACCESSORS( m_muteInBackground )
OPTION_BOOL_ACCESSORS( m_incomeSound )
OPTION_BOOL_ACCESSORS( m_skipIntro )
OPTION_BOOL_ACCESSORS( m_skipCutscenes )
OPTION_BOOL_ACCESSORS( m_disableAIContent )
// The missions' game speed, in percent of retail; Options.ini and the combo hold the index.  The
// catalog loads before there is a game.  It is the game time a tick advances, fixed when a mission
// starts, so the menu's Accept during a mission takes effect from the next one.
// a literal in the header because optionsmenu_layout.py's selfcheck reads it from there
static_assert( MISSION_GAME_SPEED_COUNT == PLAYER_GAME_SPEED_COUNT, "the missions' combo offers every player game speed" );
static Int get_missionGameSpeed( void )
{
	const Int percent = ClampPlayerGameSpeedPercent( TheGlobalData->m_missionGameSpeedPercent );
	for( Int i = 0; i < MISSION_GAME_SPEED_COUNT; ++i )
		if( PLAYER_GAME_SPEED_PERCENTS[ i ] == percent )
			return i;
	return 0;
}
static void set_missionGameSpeed( Int level )
{
	if( level < 0 || level >= MISSION_GAME_SPEED_COUNT )
		level = 0;
	TheWritableGlobalData->m_missionGameSpeedPercent = PLAYER_GAME_SPEED_PERCENTS[ level ];
}
OPTION_BOOL_ACCESSORS( m_formationDrag )
OPTION_INT_ACCESSORS( m_evacuateOrder )
OPTION_BOOL_ACCESSORS( m_buildWithoutWorker )
OPTION_BOOL_ACCESSORS( m_chromaLighting )
OPTION_INT_ACCESSORS( m_bloomIntensity )
OPTION_INT_ACCESSORS( m_menuTransitionSpeed )
OPTION_INT_ACCESSORS( m_textureFilterMode )
OPTION_INT_ACCESSORS( m_anisotropyLevel )
OPTION_INT_ACCESSORS( m_renderScale )
OPTION_INT_ACCESSORS( m_upscaler )
OPTION_INT_ACCESSORS( m_sharpening )
OPTION_INT_ACCESSORS( m_sunSize )
OPTION_INT_ACCESSORS( m_tracedLightResolution )
OPTION_INT_ACCESSORS( m_lightBounces )
OPTION_INT_ACCESSORS( m_graphicsApi )
OPTION_INT_ACCESSORS( m_lowLatency )
OPTION_BOOL_ACCESSORS( m_frameGeneration )
OPTION_BOOL_ACCESSORS( m_rayDenoiser )
OPTION_INT_ACCESSORS( m_depthOfField )
OPTION_INT_ACCESSORS( m_windowMode )
OPTION_INT_ACCESSORS( m_fullscreenScaling )
OPTION_INT_ACCESSORS( m_msaaLevel )
OPTION_BOOL_ACCESSORS( m_vsync )
OPTION_INT_ACCESSORS( m_frameRateLimit )
OPTION_INT_ACCESSORS( m_waterStyle )
OPTION_INT_ACCESSORS( m_waterReflection )
OPTION_BOOL_ACCESSORS( m_waterReflectionEnabled )
OPTION_INT_ACCESSORS( m_waterFftResolution )
OPTION_INT_ACCESSORS( m_waterRefractionQuality )
OPTION_INT_ACCESSORS( m_waterReflectionDetail )
OPTION_INT_ACCESSORS( m_cloudStyle )
OPTION_BOOL_ACCESSORS( m_classicGraphics )
OPTION_BOOL_ACCESSORS( m_detailedModels )
OPTION_BOOL_ACCESSORS( m_hdTextures )
OPTION_INT_ACCESSORS( m_lightingStyle )
OPTION_INT_ACCESSORS( m_healthBarMode )
OPTION_INT_ACCESSORS( m_healthBarColors )
// The keys follow the layout and the Grid Keys box (hotkeySchemeFor).  Options.ini's lines, the menu's
// Accept and Defaults all come through these two, in either order, so the scheme in force is always the
// one the pair names.
// A run with mods plays the Classic bar whatever the player picked (the owner's, 2026-12-21): the pick
// stays in Options.ini for the next run without mods, and the bar in force is Classic.
static Int s_hudLayoutPicked = HUD_LAYOUT_CLASSIC;
static Int get_m_hudLayout( void ) { return TheGlobalData->m_mods.empty() ? TheGlobalData->m_hudLayout : s_hudLayoutPicked; }
static void set_m_hudLayout( Int value )
{
	s_hudLayoutPicked = value;
	const Int layout = TheGlobalData->m_mods.empty() ? value : (Int)HUD_LAYOUT_RETAIL;
	TheWritableGlobalData->m_hudLayout = layout;
	TheWritableGlobalData->m_hotkeyScheme = hotkeySchemeFor( layout, TheGlobalData->m_gridKeys );
}

void OptionsCatalog_holdHudLayoutForMods( void )
{
	set_m_hudLayout( s_hudLayoutPicked );
}
static Int get_m_groupProduction( void ) { return TheGlobalData->m_groupProduction ? 1 : 0; }
static void set_m_groupProduction( Int value ) { TheWritableGlobalData->m_groupProduction = value != 0; }
static Int get_m_gridKeys( void ) { return TheGlobalData->m_gridKeys ? 1 : 0; }
static void set_m_gridKeys( Int value )
{
	TheWritableGlobalData->m_gridKeys = value != 0;
	TheWritableGlobalData->m_hotkeyScheme = hotkeySchemeFor( TheGlobalData->m_hudLayout, value != 0 );
}
OPTION_INT_ACCESSORS( m_hudWidth )
OPTION_INT_ACCESSORS( m_touchLayout )
OPTION_INT_ACCESSORS( m_playerColorScheme )
OPTION_INT_ACCESSORS( m_textLanguage )
OPTION_BOOL_ACCESSORS( m_showOrderLines )
OPTION_BOOL_ACCESSORS( m_aircraftAltitudeLine )
OPTION_BOOL_ACCESSORS( m_selectionOutlines )
OPTION_BOOL_ACCESSORS( m_unitContrast )
OPTION_BOOL_ACCESSORS( m_showNetBox )
OPTION_INT_ACCESSORS( m_incomeReadout )
OPTION_INT_ACCESSORS( m_minimapSize )
OPTION_BOOL_ACCESSORS( m_showEmptyBuildingPips )
OPTION_BOOL_ACCESSORS( m_showAllyViews )

// A box on Options > Interface > Notifications: ticked while none of its bits is in the muted mask.
#define OPTION_UNMUTED_ACCESSORS( name, field, bits )																					\
	static Int get_##name( void ) { return ( TheGlobalData->field & ( bits ) ) == 0 ? 1 : 0; }	\
	static void set_##name( Int value )																													\
	{																																														\
		if( value != 0 )																																					\
			TheWritableGlobalData->field &= ~( bits );																							\
		else																																											\
			TheWritableGlobalData->field |= ( bits );																								\
	}
OPTION_UNMUTED_ACCESSORS( FeedDefeated, m_mutedNotes, 1u << NOTE_DEFEATED | 1u << NOTE_LEFT )
OPTION_UNMUTED_ACCESSORS( FeedBuilt, m_mutedNotes, 1u << NOTE_BUILT )
OPTION_UNMUTED_ACCESSORS( FeedReady, m_mutedNotes, 1u << NOTE_READY )
OPTION_UNMUTED_ACCESSORS( FeedFired, m_mutedNotes, 1u << NOTE_FIRED )
OPTION_UNMUTED_ACCESSORS( FeedPower, m_mutedNotes, 1u << NOTE_USED )
OPTION_UNMUTED_ACCESSORS( FeedRank, m_mutedNotes, 1u << NOTE_RANK )
OPTION_UNMUTED_ACCESSORS( FeedHero, m_mutedNotes, 1u << NOTE_LOST )
OPTION_UNMUTED_ACCESSORS( FeedCaptured, m_mutedNotes, 1u << NOTE_CAPTURED )
OPTION_UNMUTED_ACCESSORS( FeedBounty, m_mutedNotes, 1u << NOTE_BOUNTY )
OPTION_UNMUTED_ACCESSORS( FeedMoney, m_mutedNotes, 1u << NOTE_MONEY )
OPTION_UNMUTED_ACCESSORS( FeedBuilders, m_mutedNotes, 1u << NOTE_NO_DOZER | 1u << NOTE_NO_WORKER )
OPTION_UNMUTED_ACCESSORS( PingLook, m_mutedPings, 1u << SIGNAL_ATTENTION )
OPTION_UNMUTED_ACCESSORS( PingAttack, m_mutedPings, 1u << SIGNAL_ATTACK )
OPTION_UNMUTED_ACCESSORS( PingHelp, m_mutedPings, 1u << SIGNAL_HELP )
OPTION_UNMUTED_ACCESSORS( PingDefend, m_mutedPings, 1u << SIGNAL_DEFEND )
OPTION_UNMUTED_ACCESSORS( PingScout, m_mutedPings, 1u << SIGNAL_SCOUT )
OPTION_UNMUTED_ACCESSORS( PingEnemy, m_mutedPings, 1u << SIGNAL_ENEMY )
OPTION_UNMUTED_ACCESSORS( PingDanger, m_mutedPings, 1u << SIGNAL_DANGER )
OPTION_UNMUTED_ACCESSORS( PingOnMyWay, m_mutedPings, 1u << SIGNAL_ON_MY_WAY )
OPTION_BOOL_ACCESSORS( m_hitFlash )
OPTION_BOOL_ACCESSORS( m_damageNumbers )
OPTION_BOOL_ACCESSORS( m_classicTargetMarkers )
OPTION_INT_ACCESSORS( m_productionBadge )
OPTION_BOOL_ACCESSORS( m_idleWorkerCamera )
OPTION_BOOL_ACCESSORS( m_useShadowVolumesForSkins )
OPTION_BOOL_ACCESSORS( m_shadowsForProjectiles )
OPTION_BOOL_ACCESSORS( m_shadowsForProps )
OPTION_BOOL_ACCESSORS( m_shadowsForParticles )
OPTION_BOOL_ACCESSORS( m_particleGroundBounce )
OPTION_BOOL_ACCESSORS( m_volumetricSmokeShadows )
OPTION_BOOL_ACCESSORS( m_useCloudMap )
OPTION_BOOL_ACCESSORS( m_smokeFireLighting )
OPTION_BOOL_ACCESSORS( m_explosionDebrisTrails )
OPTION_BOOL_ACCESSORS( m_mapLight )
OPTION_BOOL_ACCESSORS( m_teamGlow )
OPTION_BOOL_ACCESSORS( m_waterFoam )
OPTION_BOOL_ACCESSORS( m_cleanFftWater )
OPTION_BOOL_ACCESSORS( m_mapAwareWaveHeading )
OPTION_BOOL_ACCESSORS( m_underwaterClarity )
static Int get_foliageQuality( void )
{
	const GlobalData *data = TheGlobalData;
	if( data->m_lushFoliage )
		return FOLIAGE_QUALITY_ULTRA;
	if( data->m_leafLightingMotion )
		return FOLIAGE_QUALITY_HIGH;
	if( data->m_enhancedGrass )
		return FOLIAGE_QUALITY_MEDIUM;
	return data->m_groundFoliage ? FOLIAGE_QUALITY_LOW : FOLIAGE_QUALITY_OFF;
}

static void set_foliageQuality( Int step )
{
	GlobalData *data = TheWritableGlobalData;
	data->m_groundFoliage = step >= FOLIAGE_QUALITY_LOW;
	data->m_enhancedGrass = step >= FOLIAGE_QUALITY_MEDIUM;
	data->m_enhancedTrees = step >= FOLIAGE_QUALITY_HIGH;
	data->m_leafLightingMotion = step >= FOLIAGE_QUALITY_HIGH;
	data->m_lushFoliage = step >= FOLIAGE_QUALITY_ULTRA;
}

OPTION_BOOL_ACCESSORS( m_terrainRelief )
OPTION_BOOL_ACCESSORS( m_snowCover )
OPTION_BOOL_ACCESSORS( m_ragdoll )
OPTION_BOOL_ACCESSORS( m_keepWrecks )
OPTION_BOOL_ACCESSORS( m_groundMarks )
OPTION_BOOL_ACCESSORS( m_firelight )
OPTION_BOOL_ACCESSORS( m_hemiAmbient )
OPTION_BOOL_ACCESSORS( m_ambientOcclusion )
OPTION_INT_ACCESSORS( m_sunShafts )
OPTION_BOOL_ACCESSORS( m_weatherEffects )
OPTION_BOOL_ACCESSORS( m_waterSplashes )
OPTION_BOOL_ACCESSORS( m_atmosphere )
OPTION_BOOL_ACCESSORS( m_structureCollapse )
OPTION_BOOL_ACCESSORS( m_smoothMotion )
OPTION_BOOL_ACCESSORS( m_internalHdr )
OPTION_BOOL_ACCESSORS( m_heatHaze )
OPTION_BOOL_ACCESSORS( m_fullDetailAtDistance )
OPTION_INT_ACCESSORS( m_shadowQuality )
OPTION_INT_ACCESSORS( m_graphicsQuality )

//-----------------------------------------------------------------------------
static const unsigned TheMsaaSamples[ OPTION_MSAA_LEVEL_COUNT ] = { 0, 2, 4, 8, 16 };

unsigned msaaSamplesForLevel( Int level )
{
	if( level <= 0 || level >= OPTION_MSAA_LEVEL_COUNT )
		return 0;
	return TheMsaaSamples[ level ];
}

//-----------------------------------------------------------------------------
static const Int TheFrameRateLimits[ FRAME_RATE_LIMIT_COUNT ] = { 0, 240, 144, 120, 60, 180, 165, 30 };
// the combo box's order, entry to level: Off, 240, 180, 165, 144, 120, 60, and the phone's 30, which the
// desktop box leaves off its end (clampOptionValue reads a stored 30 there as 60)
static const Int TheFrameRateLimitEntries[ FRAME_RATE_LIMIT_COUNT ] = { 0, 1, 5, 6, 2, 3, 4, 7 };
// the phone's box: 60 and 30
static const Int ThePhoneFrameRateLimitEntries[] = { FRAME_RATE_LIMIT_60, FRAME_RATE_LIMIT_30 };

Int frameRateLimitForLevel( Int level )
{
	if( level <= 0 || level >= FRAME_RATE_LIMIT_COUNT )
		return 0;
	return TheFrameRateLimits[ level ];
}

// the Smoke box's order, entry to level: Off, Original, Thick, Very Thick
static const Int TheSmokeEntries[ SMOKE_LEVEL_COUNT ] = { SMOKE_LEVEL_OFF, 0, 1, 2 };

// the HudLayout box's order, entry to layout: Reforged, Classic, Key Grid; 1 is no layout any more
static const Int TheHudLayoutEntries[] = { HUD_LAYOUT_CLASSIC, HUD_LAYOUT_RETAIL, HUD_LAYOUT_GRID };

/// the rows whose box lists their levels in an order of its own, or NULL
static const Int *optionEntryOrder( const OptionDef& def, Int *count )
{
	if( strcmp( def.iniKey, "FrameRateLimit" ) == 0 )
	{
		if( TheGlobalData && TheGlobalData->m_touchControls )
		{
			*count = (Int)( sizeof( ThePhoneFrameRateLimitEntries ) / sizeof( ThePhoneFrameRateLimitEntries[ 0 ] ) );
			return ThePhoneFrameRateLimitEntries;
		}
		*count = FRAME_RATE_LIMIT_COUNT;
		return TheFrameRateLimitEntries;
	}
	if( strcmp( def.iniKey, "Smoke" ) == 0 )
	{
		*count = SMOKE_LEVEL_COUNT;
		return TheSmokeEntries;
	}
	if( strcmp( def.iniKey, "HudLayout" ) == 0 )
	{
		*count = (Int)( sizeof( TheHudLayoutEntries ) / sizeof( TheHudLayoutEntries[ 0 ] ) );
		return TheHudLayoutEntries;
	}
	return NULL;
}

Int optionEntryForValue( const OptionDef& def, Int value )
{
	Int count = 0;
	const Int *order = optionEntryOrder( def, &count );
	if( order )
	{
		for( Int entry = 0; entry < count; ++entry )
			if( order[ entry ] == value )
				return entry;
		return 0;
	}
	return value - def.lo;
}

Int optionValueForEntry( const OptionDef& def, Int entry )
{
	Int count = 0;
	const Int *order = optionEntryOrder( def, &count );
	if( order )
		return entry >= 0 && entry < count ? order[ entry ] : 0;
	return def.lo + entry;
}

//-----------------------------------------------------------------------------
Int msaaLevelForSamples( unsigned samples )
{
	Int level = 0;
	for( Int i = 1; i < OPTION_MSAA_LEVEL_COUNT; ++i )
	{
		if( TheMsaaSamples[ i ] <= samples )
			level = i;
	}
	return level;
}

//-----------------------------------------------------------------------------
// The options screen's merged lists (OptionsCatalog.h).
Int textureFilteringEntry( Int filter, Int anisotropy )
{
	if( filter < TEXTURE_FILTER_ANISOTROPIC )
		return max( 0, filter );
	if( anisotropy > 0 && anisotropy <= 4 )
		return 2;
	if( anisotropy > 4 && anisotropy <= 8 )
		return 3;
	return 4;
}

void textureFilteringRows( Int entry, Int *filter, Int *anisotropy )
{
	entry = max( 0, min( entry, (Int)TEXTURE_FILTERING_ENTRY_COUNT - 1 ) );
	if( entry < TEXTURE_FILTER_ANISOTROPIC )
	{
		*filter = entry;
		return;
	}
	*filter = TEXTURE_FILTER_ANISOTROPIC;
	*anisotropy = 4 << ( entry - TEXTURE_FILTER_ANISOTROPIC );
}

Int waterReflectionsEntry( Int enabled, Int mode )
{
	return enabled ? 1 + max( 0, min( mode, (Int)WATER_REFLECTION_COUNT - 1 ) ) : 0;
}

void waterReflectionsRows( Int entry, Int *enabled, Int *mode )
{
	entry = max( 0, min( entry, (Int)WATER_REFLECTIONS_ENTRY_COUNT - 1 ) );
	*enabled = entry > 0 ? 1 : 0;
	if( entry > 0 )
		*mode = entry - 1;
}

//-----------------------------------------------------------------------------
// Glow, as levels.  GlobalData keeps the percentage the renderer reads and GameData.ini can still
// set it directly, so nothing downstream of here knows the levels exist; Options.ini and the menu
// hold the index of one of these entries.  The index kept its meaning when Ultra was added: an
// Options.ini saved with the four old levels (off, subtle, normal, strong) reads 0 to 3 as Off,
// Low, Medium and High.  The renderer scales every one of its numbers off the percentage.
static const Int TheBloomPercents[ BLOOM_LEVEL_COUNT ] = { 0, 25, 50, 75, 100 };

static Int clampLevel( Int level, Int count )
{
	if( level < 0 )
		return 0;
	if( level >= count )
		return count - 1;
	return level;
}

/** The level whose percentage is nearest the one GlobalData is holding.  It has to be nearest
	* rather than exact: GameData.ini sets these fields to any number it likes, and the combo box
	* still has to show something rather than falling back to the first entry and reading as off. */
static Int nearestLevel( const Int *percents, Int count, Int percent )
{
	Int best = 0;
	for( Int i = 1; i < count; ++i )
	{
		const Int here = percents[ i ] > percent ? percents[ i ] - percent : percent - percents[ i ];
		const Int sofar = percents[ best ] > percent ? percents[ best ] - percent : percent - percents[ best ];
		if( here < sofar )
			best = i;
	}
	return best;
}

// Bare -smoke is 2, and 4 is where the thicker smoke was measured at 0.7 ms a frame over a burning
// column.  The switch goes to 8; a level for that would be a slider position nobody could see
// through.  Off is a thickness below zero, which no -smoke asks for: the particle manager takes the
// decorative smoke away (particleSmokeIsDecorative) and nothing else reads the sign.
static const Int TheSmokeThicknesses[ SMOKE_LEVEL_COUNT ] = { 0, 2, 4, -1 };

static Int get_smokeLevel( void )
{
	return nearestLevel( TheSmokeThicknesses, SMOKE_LEVEL_COUNT, REAL_TO_INT( TheGlobalData->m_smokeThickness ) );
}

static void set_smokeLevel( Int level )
{
	TheWritableGlobalData->m_smokeThickness = (Real)TheSmokeThicknesses[ clampLevel( level, SMOKE_LEVEL_COUNT ) ];
}

static Int get_bloomLevel( void )
{
	return nearestLevel( TheBloomPercents, BLOOM_LEVEL_COUNT, TheGlobalData->m_bloomIntensity );
}

static void set_bloomLevel( Int level )
{
	TheWritableGlobalData->m_bloomIntensity = TheBloomPercents[ clampLevel( level, BLOOM_LEVEL_COUNT ) ];
}

//-----------------------------------------------------------------------------
// The catalog.
//
// widgetName and labelKey are empty for every row that has no control in OptionsMenu.wnd yet.
// The menu passes skip those rows, so a setting can live here - loaded, saved, clamped - before it
// has anywhere to be clicked.
//
// A widget name is the layout file plus the control name, which is what nameToKey wants; OPT_WND
// spells the layout once instead of seventeen times.
//-----------------------------------------------------------------------------
#define OPT_WND( control )	"OptionsMenu.wnd:" control

const OptionDef TheOptionCatalog[] =
{
	// iniKey, widgetName, labelKey, kind, apply, lo, hi, get, set

	// No control: the margin's size is read nowhere, only whether it is above 0, which lets a manual
	// pan pull the camera back inside limits a scripted path widened.  An empty widgetName makes the
	// menu passes skip the row, so Options.ini still loads and clamps it.  UseCameraConstraints left
	// the catalog: the camera keeps the map's own limits as the game shipped, and only -noViewLimit
	// lifts them.

	{ "CameraBoundaryMargin", "", "",
		OPTION_INT, APPLY_LIVE, 0, 1000,
		get_m_cameraBoundaryMargin, set_m_cameraBoundaryMargin },

	// Retail refuses to edge-scroll in a window because the cursor can legitimately sit on the
	// border while you reach for something else; on a second monitor, or borderless, that is
	// exactly the behaviour you want back.  Borderless turns it on whatever this says
	// (applyWindowMode).  On Options > Controls.
	{ "EdgeScrollInWindowedMode",	OPT_WND( "CheckEdgeScrollWindowed" ), "GUI:EdgeScrollWindowed",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_edgeScrollInWindowedMode, set_m_edgeScrollInWindowedMode },

	// On Options > Controls in both interfaces, with the building placement rows below it, all off
	// until ticked.  The key is new: the old one (GridBuildPlacement) sits in every Options.ini saved
	// while it defaulted on, as a "yes" nobody chose.  GameData.ini keeps the old name.  The two 45
	// degree boxes went with GitHub #292 and #300: Ctrl held is the 45 degree step for the camera and
	// a dragged building alike, and an old CameraSnapTo45 or BuildSnapTo45 line is a key nothing reads.
	// Off, a structure goes wherever the cursor is and the white grid lines under the ghost go
	// with it; the red wash over cells nothing can stand on stays (W3DInGameUI::drawBuildGrid).
	{ "BuildGrid",								OPT_WND( "CheckGridBuild" ), "GUI:GridBuild",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_gridBuildPlacement, set_m_gridBuildPlacement },

	// InGameUI::snapPlacementToNeighbour: a structure dropped within a few cells of another lands
	// flush against its edge.
	{ "BuildSnapToNeighbour",			OPT_WND( "CheckSnapBuildNeighbour" ), "GUI:SnapBuildNeighbour",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_snapBuildToNeighbour, set_m_snapBuildToNeighbour },

	// InGameUI::nudgePlacementToLegal: a structure whose spot is blocked slides to the nearest one it
	// fits.  A key of its own: NudgeBuildPlacement, the one it had before it was forced on, can still
	// be a "yes" in an Options.ini saved back then.
	{ "BuildNudge",								OPT_WND( "CheckNudgeBuild" ), "GUI:NudgeBuild",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_nudgeBuildPlacement, set_m_nudgeBuildPlacement },

	// MiddleMousePans used to sit here.  There is nothing left to choose: a right drag pans and a
	// middle drag turns the camera.

	// On Options > Controls in both interfaces, off until ticked: players split on whether the wheel
	// should chase the cursor.  A new key for the snaps' reason above: ZoomToCursor is a "yes" in
	// every Options.ini saved while it defaulted on.
	{ "WheelZoomToCursor",				OPT_WND( "CheckZoomToCursor" ), "GUI:ZoomToCursor",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_zoomToCursor, set_m_zoomToCursor },

	// How far one wheel notch moves the camera, in percent of the 60 units it always moved.  The
	// scroll speed above never touched the wheel; this is the wheel's own.  On Options > Controls.
	{ "ZoomSpeed",								OPT_WND( "SliderZoomSpeed" ), "GUI:ZoomSpeed",
		OPTION_INT, APPLY_LIVE, 25, 300,
		get_m_zoomSpeed, set_m_zoomSpeed },

	// How far two fingers dragging the map slide the camera, in percent of their own way: 100 keeps the
	// ground under them, 200 crosses the map twice as fast.  TouchControls' gesture reads it every frame;
	// the row shows only under touch (OptionsMenu.cpp's hidePhoneRows).  Client only.  On Options > Controls.
	{ "TouchDragSpeed",						OPT_WND( "SliderTouchDragSpeed" ), "GUI:TouchDragSpeed",
		OPTION_INT, APPLY_LIVE, 50, 200,
		get_m_touchDragSpeed, set_m_touchDragSpeed },

	// The battlefield from far off down a narrow cone, so a unit is the same size wherever it
	// stands on the screen.  The heading stays the player's.  On Options > Controls.
	{ "IsometricCamera",					OPT_WND( "CheckIsometricCamera" ), "GUI:IsometricCamera",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_isometricCamera, set_m_isometricCamera },

	// Whether blasts and scripts may shake the view; W3DView asks at each shake, and one under way
	// settles by itself.  On Options > Controls.  It costs no frame time, so no quality row.
	{ "CameraShake",							OPT_WND( "CheckCameraShake" ), "GUI:CameraShake",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_cameraShake, set_m_cameraShake },

	// Issue 313: Eastern Everglades and Rocky Rampage fake their lightning with a map script's white
	// additive fade, and the missions use it for blasts.  Off, W3DStatusCircle draws no additive fade;
	// the logic never reads the fade, so it is the player's own.  On Options > Controls by Camera Shake.
	{ "ScreenFlashes",						OPT_WND( "CheckScreenFlashes" ), "GUI:ScreenFlashes",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_screenFlashes, set_m_screenFlashes },

	// A match opens as far out as the wheel goes, or 300 over the ground (View::setZoomToStart).
	// Read when the map loads, so it counts from the next match.  On Options > Controls in both
	// interfaces.  A new key for the snaps' reason above: StartAtMaxZoom is a "yes" in old files.
	{ "OpenAtMaxZoom",						OPT_WND( "CheckStartAtMaxZoom" ), "GUI:StartAtMaxZoom",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_startAtMaxZoom, set_m_startAtMaxZoom },

	// Game speed for the campaign and the generals' challenge: 1.0x, 1.25x, 1.5x or 2.0x, the game
	// time each of the same 30 ticks a second advances, set when a mission starts.  The skirmish lobby
	// has its own combo and a network match plays its mode's fixed speed (1.5x in a room or on LAN, 1.0x
	// ranked and against the AI online), so this one never touches either.
	// On Options > Interface.
	{ "MissionGameSpeed",					OPT_WND( "ComboGameSpeedMissions" ), "GUI:GameSpeedMissions",
		OPTION_ENUM, APPLY_LIVE, 0, MISSION_GAME_SPEED_COUNT - 1,
		get_missionGameSpeed, set_missionGameSpeed },

	// Start at the main menu: no EA logo, no sizzle reel (a player's suggestion of 2026-11-29).  Read
	// once at the end of GameEngine::init, so a change counts from the next launch.  Off by default.
	// On Options > Interface.
	{ "SkipIntro",								OPT_WND( "CheckSkipIntro" ), "GUI:SkipIntro",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_skipIntro, set_m_skipIntro },

	// No movie files in the campaign and the challenge: the mission's briefing movie on the load screen
	// (its voice still plays), the campaign's final victory movie and a script's full-screen movie.
	// Scripted camera scenes in the world still play.  Client only: no movie ever told the logic it
	// ended (Display::stopMovie).  Off by default.  On Options > Interface.
	{ "SkipCutscenes",						OPT_WND( "CheckSkipCutscenes" ), "GUI:SkipCutscenes",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_skipCutscenes, set_m_skipCutscenes },

	// Turn off AI-generated mode announcers (Apocalypse and Direct Strike), AI-generated plain-side
	// general portraits (falling back to each side's Command Center) and the painted game-mode cards
	// (falling back to the drawn emblems).  Upscaled textures stay on.  Client only, live.  Off by
	// default.  On Options > Interface.
	{ "DisableAIContent",					OPT_WND( "CheckDisableAIContent" ), "GUI:DisableAIContent",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_disableAIContent, set_m_disableAIContent },

	// Pixels the pointer may travel with a button held before the press stops being a click and
	// starts a selection box, a camera drag or a formation line.  Mouse.ini says 25, which is the
	// default here; a high-DPI mouse wants more and a small screen less.
	{ "DragTolerance",						OPT_WND( "SliderDragTolerance" ), "GUI:DragTolerance",
		OPTION_INT, APPLY_LIVE, 2, 50,
		get_m_dragTolerance, set_m_dragTolerance },

	// Looping world ambience - birds, wind, water, a town - on a slider of its own beside Sound FX,
	// which no longer reaches it.  AudioManager::isAmbientSound says what counts.  On Options > Audio.
	{ "AmbientVolume",						OPT_WND( "SliderAmbientVolume" ), "GUI:AmbientVolume",
		OPTION_INT, APPLY_LIVE, 0, 100,
		get_m_ambientVolume, set_m_ambientVolume },

	// The game modes' announcers (Apocalypse, Art of Defense, Direct Strike) on a slider of their own
	// beside Voice.  A line's own volume is multiplied by it, under whichever slider its event's Type
	// already answered to (Sound FX for AnnouncerReforged.ini's ui lines) and Master.  0 says nothing.
	{ "AnnouncerVolume",					OPT_WND( "SliderAnnouncerVolume" ), "GUI:AnnouncerVolume",
		OPTION_INT, APPLY_LIVE, 0, 100,
		get_m_announcerVolume, set_m_announcerVolume },

	// One slider over the other four: music, effects, voices and ambience are each multiplied by it,
	// a unit's reply with its boost included.  Movies follow it through the voice volume.
	{ "MasterVolume",							OPT_WND( "SliderMasterVolume" ), "GUI:MasterVolume",
		OPTION_INT, APPLY_LIVE, 0, 100,
		get_m_masterVolume, set_m_masterVolume },

	// A skirmish or multiplayer match's music answers the fight: a calmer track of the side's own
	// playlist while nothing happens, a harder one when guns fire near the camera or at your forces
	// (MusicManager::update).  Off leaves the music to the map's scripts, as retail had it.
	{ "DynamicMusic",							OPT_WND( "CheckDynamicMusic" ), "GUI:DynamicMusic",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_dynamicMusic, set_m_dynamicMusic },

	// Retail's mix: no sound travel delay, air, doppler, room, occlusion, duck, limiter, battle voice
	// budget, shot folding, reply limits, zoom mix, ambience bed or music following the fight.  On by
	// default, since off is what the fork added.  The audio manager takes it up on its next pass
	// (MilesAudioManager::applyLegacySound), the room and the bed included.  Master volume, the device
	// and the speakers stay as they are.  On Options > Audio.
	{ "LegacySound",							OPT_WND( "CheckLegacySound" ), "GUI:LegacySound",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_legacySound, set_m_legacySound },

	// Silent while another window has the focus, as retail always was; off keeps the game heard
	// behind a browser or a second monitor's window.  Read at the next focus change.  On Options > Audio.
	{ "MuteInBackground",					OPT_WND( "CheckMuteInBackground" ), "GUI:MuteInBackground",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_muteInBackground, set_m_muteInBackground },

	// The cash ding each time money comes in: a supply truck's drop, an oil derrick's tick, a hacker's
	// pay (Money::deposit).  Off skips only the sound; the deposit, and the shared random stream the
	// sound would have read without advancing, are untouched.  On by default, since off is what the
	// fork added (a player's suggestion of 2026-11-28).  Read at each deposit.  On Options > Audio.
	{ "IncomeSound",							OPT_WND( "CheckIncomeSound" ), "GUI:IncomeSound",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_incomeSound, set_m_incomeSound },

	// With the move, attack move or guard key armed, a left drag over the ground spreads the
	// selection along the line drawn instead of sending everyone to one point.  On Options > Controls.
	{ "FormationDrag",						OPT_WND( "CheckFormationDrag" ), "GUI:FormationDrag",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_formationDrag, set_m_formationDrag },

	// Whether a vehicle transport's Evacuate asks for a spot to unload at or empties it where it stands
	// (the owner, 2026-12-23).  Alt does the other.  On Options > Controls.
	{ "EvacuateOrder",						OPT_WND( "ComboBoxEvacuateOrder" ), "GUI:EvacuateOrder",
		OPTION_ENUM, APPLY_LIVE, 0, EVACUATE_ORDER_COUNT - 1,
		get_m_evacuateOrder, set_m_evacuateOrder },

	// With nothing selected the command bar shows one of your builders' buildings, and a structure put
	// down from it goes to the idle builder nearest the site.  Client only: the logic already hands a
	// placement with no qualifying selected builder to one (MSG_DOZER_CONSTRUCT), so off only takes
	// the bar away, as 1.04 had it.  The bar picks it up on its next evaluation.  On Options > Controls.
	{ "BuildWithoutWorker",				OPT_WND( "CheckBuildWithoutWorker" ), "GUI:BuildWithoutWorker",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_buildWithoutWorker, set_m_buildWithoutWorker },

	// The match on Razer hardware: the command bar on the letter keys, power on the digits,
	// superweapons on the numpad, money on the mousepad.  Only during a match; off, and in every
	// menu, the keyboard goes back to whatever Synapse wants to do with it.  On Options > Controls.
	{ "ChromaLighting",						OPT_WND( "CheckChromaLighting" ), "GUI:ChromaLighting",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_chromaLighting, set_m_chromaLighting },

	// Percent of the speed the menu slides and fades were authored at. 100 is what the artists
	// drew; higher gets you through the shell faster, and nothing about a menu animation is worth
	// waiting for on the four hundredth launch.  On Options > Interface.
	{ "MenuTransitionSpeed",			OPT_WND( "SliderMenuTransitionSpeed" ), "GUI:MenuTransitionSpeed",
		OPTION_INT, APPLY_LIVE, 25, 400,
		get_m_menuTransitionSpeed, set_m_menuTransitionSpeed },

	// 0 bilinear, 1 trilinear, 2 anisotropic. Retail shipped bilinear with point mip selection,
	// which is a 2003 fill-rate budget and is why distant ground shimmers; 0 is the default, and 2 is
	// what the presets from Medium up fill in. WW3D2 cannot see GlobalData, so W3DDisplay::draw
	// compares this with the mode it last pushed and rebuilds the filter table when they differ
	// (followTextureFilter): a change shows on the next picture.  A combo box on the Graphics page;
	// stored as the same decimal the hand-edited key always was.
	{ "TextureFilter",						OPT_WND( "ComboBoxTextureFilter" ), "GUI:TextureFilter",
		OPTION_ENUM, APPLY_LIVE, 0, TEXTURE_FILTER_MODE_COUNT - 1,
		get_m_textureFilterMode, set_m_textureFilterMode },

	// Samples anisotropic filtering may take. 0 means whatever the card offers, capped at 16, and
	// asking for more than the card has still gets you the card's answer. Only read when the filter
	// above is anisotropic.  The slider beside the filter box; followed with it.
	{ "Anisotropy",								OPT_WND( "SliderAnisotropy" ), "GUI:Anisotropy",
		OPTION_INT, APPLY_LIVE, 0, 16,
		get_m_anisotropyLevel, set_m_anisotropyLevel },

	// Percent of the screen's width and height the world is drawn at; the post chain scales it up
	// and the interface stays sharp over it.  100 is the screen's own size and the default.  Direct3D
	// 11 only: W3DDisplay::draw hands it to the device every frame, which takes it at the top of the
	// next one.  The slider under MSAA on the Graphics page.
	{ "RenderScale",							OPT_WND( "SliderRenderScale" ), "GUI:RenderScale",
		OPTION_INT, APPLY_LIVE, 50, 100,
		get_m_renderScale, set_m_renderScale },

	// How the world drawn below 100 comes up to the screen: a bilinear stretch, AMD's FidelityFX
	// Super Resolution 1 edge adaptive upsampling, about 0.1 ms more at 1080p, or NVIDIA's DLSS Super
	// Resolution on an RTX card, which also runs at 100 as anti-aliasing (EASU where it cannot).
	// Direct3D 11 only, read by the post chain every frame (pushDirect3D11Post).
	{ "Upscaler",									OPT_WND( "ComboBoxUpscaler" ), "GUI:Upscaler",
		OPTION_ENUM, APPLY_LIVE, 0, UPSCALER_COUNT - 1,
		get_m_upscaler, set_m_upscaler },

	// Depth of field after the tone curve (dx11post.cpp): a lens focused on the screen's centre while
	// the interface is away (a script's letterbox, -cinema, the freecam, the menu's map), and at
	// Tilt-Shift a light blur over the top and bottom of the screen in play as well.  Direct3D 11,
	// read every frame (pushDirect3D11Post); nothing under Classic, which runs no chain.
	{ "DepthOfField",								OPT_WND( "ComboBoxDepthOfField" ), "GUI:DepthOfField",
		OPTION_ENUM, APPLY_LIVE, 0, DEPTH_OF_FIELD_COUNT - 1,
		get_m_depthOfField, set_m_depthOfField },

	// The post chain's sharpen in hundredths: 0 leaves the picture as drawn, 35 is the amount it
	// always ran at.  Under a render scale it runs after the upscale.  Over a multisampled scene the
	// pass is a fixed soften in FXAA's place and this does not reach it.
	{ "Sharpening",								OPT_WND( "SliderSharpening" ), "GUI:Sharpening",
		OPTION_INT, APPLY_LIVE, 0, 100,
		get_m_sharpening, set_m_sharpening },

	// The sun's disc in tenths of a degree, read by the Ray Traced shadow level alone: a shadow is
	// hard at its caster's foot and spreads by this angle times the gap.  23 is the 0.04 radians the
	// trace was written with; the real sun is about 5.
	{ "SunSize",										OPT_WND( "SliderSunSize" ), "GUI:SunSize",
		OPTION_INT, APPLY_LIVE, 5, 50,
		get_m_sunSize, set_m_sunSize },

	// The Ray Traced level's point light rays and occlusion rays, in hundredths of the screen: at 100
	// a light casts one ray for every two by two pixels and every half size pixel traces its occlusion
	// each frame; at 50 a ray covers four by four and the occlusion's pixels take turns in fours; at 25
	// eight by eight and sixteens.  The sun's own shadow is traced at every pixel whatever this says.
	{ "TracedLightResolution",				OPT_WND( "SliderTracedLightResolution" ), "GUI:TracedLightResolution",
		OPTION_INT, APPLY_LIVE, 25, 100,
		get_m_tracedLightResolution, set_m_tracedLightResolution },

	// The Ray Traced level's bounce light: 0 off, else the surfaces one path a half size pixel may
	// strike before it gives up (dx11raybounce.cpp).  One is the screen's light spilling onto what faces it.
	{ "LightBounces",								OPT_WND( "SliderLightBounces" ), "GUI:LightBounces",
		OPTION_INT, APPLY_LIVE, 0, 8,
		get_m_lightBounces, set_m_lightBounces },

	// The bounce light filtered three times across what the depth says is one surface, and spread
	// to the full screen by depth instead of bilinear (dx11raybounce.cpp).  Nothing without bounces.
	{ "RayDenoiser",								OPT_WND( "CheckRayDenoiser" ), "GUI:RayDenoiser",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_rayDenoiser, set_m_rayDenoiser },

	// Direct3D 11 or Direct3D 9, from the next start: the menu's -d3d9.  W3DDisplay::init reads it
	// once, before the device is made; -d3d9 on the command line still wins for its run.
	{ "GraphicsApi",								OPT_WND( "ComboBoxGraphicsApi" ), "GUI:GraphicsApi",
		OPTION_ENUM, APPLY_RESTART, 0, GRAPHICS_API_COUNT - 1,
		get_m_graphicsApi, set_m_graphicsApi },

	// Five rows used to sit here: the placement range ring, workers returning to supply, detailed
	// build tooltips, the HUD overlay and replay archiving.  Every one of them is now on for
	// everybody, decided in GlobalData's constructor, so there is nothing left to load or save.
	// Grid placement, snap-to-45 building rotation and the nudge left with them and came back to
	// Options > Controls, above, off until ticked.

	// Glow: off, low, medium, high, ultra.  Off is the default, set in GlobalData's
	// constructor.  The key is "Bloom", not "Glow" or "BloomLevel" - it predates the levels and an
	// Options.ini in the wild already spells it this way.  The "What Glows" threshold row that sat
	// under it is gone: a lower threshold only ever bloomed the buildings and the sand, so the
	// level decides it, and a BloomThreshold line an older Options.ini kept is ignored.
	{ "Bloom",										OPT_WND( "ComboBoxBloom" ), "GUI:Bloom",
		OPTION_ENUM, APPLY_LIVE, 0, BLOOM_LEVEL_COUNT - 1,
		get_bloomLevel, set_bloomLevel },

	// Fullscreen, borderless or windowed.  The old Windowed flag in GameData.ini seeds this and is
	// then derived back from it, so the device layer keeps reading the boolean it always read.
	// The window's style at startup is still settled by CreateWindow in WinMain, which runs before
	// the engine exists and reads this key itself through EarlyOptions.h; changing it while the game
	// is up restyles that window and rebuilds the device (W3DDisplay::setDisplayMode).
	{ "WindowMode",								OPT_WND( "ComboBoxWindowMode" ), "GUI:WindowMode",
		OPTION_ENUM, APPLY_DEVICE_RESET, 0, WINDOW_MODE_COUNT - 1,
		get_m_windowMode, set_m_windowMode },

	// How fullscreen fills a monitor whose shape the picture does not have: stretched, or the
	// picture's own shape with black bars.  The monitor keeps its mode and DX8Wrapper places the
	// window (Apply_Fullscreen_Display); W3DDisplay::setDisplayMode pushes the choice in.
	{ "FullscreenScaling",				OPT_WND( "ComboBoxFullscreenScaling" ), "GUI:FullscreenScaling",
		OPTION_ENUM, APPLY_DEVICE_RESET, 0, FULLSCREEN_SCALING_COUNT - 1,
		get_m_fullscreenScaling, set_m_fullscreenScaling },

	// Multisampling, as an index into 0/2/4/8/16 rather than a sample count - the device offers
	// those and nothing between them, so a slider would spend most of its travel on values that
	// silently round down.  W3DDisplay::init hands it to whichever device presents, once.  The
	// Direct3D 11 scene takes it on its post-process target and drops its FXAA while it has samples.
	{ "MSAA",											OPT_WND( "ComboBoxMSAA" ), "GUI:MSAA",
		OPTION_ENUM, APPLY_RESTART, 0, OPTION_MSAA_LEVEL_COUNT - 1,
		get_m_msaaLevel, set_m_msaaLevel },

	// Wait for the monitor.  Off is what the uncapped picture shipped as: D3D9 honours the
	// presentation interval in a window, so leaving this on would pin a windowed game to the
	// refresh the way fullscreen used to be pinned.  The device has to be reset; Accept does that.
	{ "VSync",										OPT_WND( "CheckVSync" ), "GUI:VSync",
		OPTION_BOOL, APPLY_DEVICE_RESET, 0, 1,
		get_m_vsync, set_m_vsync },

	// NVIDIA Reflex on a GeForce, AMD Anti-Lag 2 on a Radeon: the driver holds the top of each pass
	// back by as long as the GPU is behind, so the input read after it reaches the next picture.  On
	// with Boost keeps a GeForce's clocks up as well; Anti-Lag 2 has no boost and takes it as On.
	// Nothing on other cards or under -d3d9.  Read every pass (W3DDisplay::waitForFrameQueue).
	{ "LowLatency",								OPT_WND( "ComboBoxLowLatency" ), "GUI:LowLatency",
		OPTION_ENUM, APPLY_LIVE, 0, 2,
		get_m_lowLatency, set_m_lowLatency },

	// A picture between every two the world draws: this frame's world moved back half along the
	// camera's motion vectors, with this frame's interface over it, presented before it.  With VSync
	// each picture takes a refresh; without, the newer waits half the frames' spacing.  Units move
	// in steps of the drawn frames, since the vectors carry the camera alone.  Read every pass.
	{ "FrameGeneration",					OPT_WND( "CheckFrameGeneration" ), "GUI:FrameGeneration",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_frameGeneration, set_m_frameGeneration },

	// A ceiling on the pictures a second, for a card that runs hot drawing hundreds of them (GitHub
	// #149).  GameEngine::execute waits out the rest of each picture's time after the present; the
	// logic is paced by its own clock and the cap never goes under the logic's rate.  Off is the
	// uncapped picture in a match; the shell and its menus hold 60 under Off (#153) and the picked
	// limit otherwise.
	{ "FrameRateLimit",						OPT_WND( "ComboBoxFrameRateLimit" ), "GUI:FrameRateLimit",
		OPTION_ENUM, APPLY_LIVE, 0, FRAME_RATE_LIMIT_COUNT - 1,
		get_m_frameRateLimit, set_m_frameRateLimit },

	// Water selects a complete surface path, including geometry and reflections. The water
	// object applies it at the next frame boundary, including while the options menu is paused.
	{ "WaterStyle", OPT_WND( "ComboBoxWaterStyle" ), "GUI:WaterStyle",
		OPTION_ENUM, APPLY_LIVE, 0, WATER_STYLE_COUNT - 1,
		get_m_waterStyle, set_m_waterStyle },

	// Modern water reads the mode each frame and refreshes its reflection target on a change.
	// Keep this independent of WaterStyle so Classic can retain a choice for a later Modern switch.
	{ "WaterReflection", OPT_WND( "ComboBoxWaterReflection" ), "GUI:WaterReflection",
		OPTION_ENUM, APPLY_LIVE, 0, WATER_REFLECTION_COUNT - 1,
		get_m_waterReflection, set_m_waterReflection },

	{ "WaterReflectionEnabled", OPT_WND( "CheckWaterReflectionEnabled" ), "GUI:WaterReflectionEnabled",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_waterReflectionEnabled, set_m_waterReflectionEnabled },

	{ "WaterFftResolution", OPT_WND( "ComboBoxWaterFftResolution" ), "GUI:WaterFftResolution",
		OPTION_ENUM, APPLY_LIVE, 0, WATER_FFT_RESOLUTION_COUNT - 1,
		get_m_waterFftResolution, set_m_waterFftResolution },

	{ "WaterRefractionQuality", OPT_WND( "ComboBoxWaterRefractionQuality" ), "GUI:WaterRefractionQuality",
		OPTION_ENUM, APPLY_LIVE, 0, WATER_REFRACTION_QUALITY_COUNT - 1,
		get_m_waterRefractionQuality, set_m_waterRefractionQuality },

	{ "WaterReflectionDetail", OPT_WND( "ComboBoxWaterReflectionDetail" ), "GUI:WaterReflectionDetail",
		OPTION_ENUM, APPLY_LIVE, 0, WATER_REFLECTION_DETAIL_COUNT - 1,
		get_m_waterReflectionDetail, set_m_waterReflectionDetail },

	// The clean FFT waves: a depth-aware spectrum with filtered light and crest foam (the SDL Modern
	// water on Linux only, off under Classic graphics).  Options.ini only, no box; off by default.
	{ "CleanFftWater", "", "", OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_cleanFftWater, set_m_cleanFftWater },

	// Swells that bend toward the shore and drop behind islands (the SDL Modern water only, off under
	// Classic graphics).  An opt-in of its own, so the quality slider leaves it alone.
	{ "MapAwareWaveHeading", OPT_WND( "CheckMapAwareWaveHeading" ), "GUI:MapAwareWaveHeading",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_mapAwareWaveHeading, set_m_mapAwareWaveHeading },

	// Shallow shelves and ruins show through the sea where the map's authored opacity hid them;
	// broad flat basins and deep water keep it (the SDL Modern water only, off under Classic graphics,
	// never on rivers).  An opt-in of its own like the row above.
	{ "UnderwaterClarity", OPT_WND( "CheckUnderwaterClarity" ), "GUI:UnderwaterClarity",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_underwaterClarity, set_m_underwaterClarity },

	// Client appearance only; hazard area, lifetime and damage remain unchanged.
	{ "CloudStyle", OPT_WND( "ComboBoxCloudStyle" ), "GUI:CloudStyle",
		OPTION_ENUM, APPLY_LIVE, 0, CLOUD_STYLE_COUNT - 1,
		get_m_cloudStyle, set_m_cloudStyle },

	// Classic or Reforged.  Classic is the picture the game shipped with: its own textures, EA's
	// ground tile, no normal maps, the stencil shadows and no post effects, and it is what a key-less
	// file gets.  The upscaled archives are mounted before GlobalData exists, so Win32BIGFileSystem
	// reads this key out of Options.ini itself, with the same default, and everything else takes it
	// once while the device starts.  Unticking the box in the menu fills in the High preset, which is
	// the Reforged look in one click; ticking it takes the fork's rows of the slider back to their first step.
	{ "ClassicGraphics",					OPT_WND( "CheckClassicGraphics" ), "GUI:ClassicGraphics",
		OPTION_BOOL, APPLY_RESTART, 0, 1,
		get_m_classicGraphics, set_m_classicGraphics },

	// The rebuilt models, the Reforged*.big beside the exe other than the base art (textures, normals,
	// terrain).  An optional download: none of them is in the INI CRC, which hashes the retail copy
	// each one covers, so a player with them plays a player without.  Mounted before GlobalData
	// exists, so Win32BIGFileSystem reads the key itself, and the menu treats it as it treats
	// ClassicGraphics: the box shows the file and Accept writes only the file.  On, so a player who
	// took the download sees it; Classic never mounts them whatever this says.
	{ "DetailedModels",						OPT_WND( "CheckDetailedModels" ), "GUI:DetailedModels",
		OPTION_BOOL, APPLY_RESTART, 0, 1,
		get_m_detailedModels, set_m_detailedModels },

	// The base art: ReforgedTextures (EA's textures upscaled twice), ReforgedTerrain (the ground tiles
	// at twice the size) and ReforgedNormals, which nothing has read since the normal maps went on
	// 2026-10-06.  An optional download like the models and out of the INI CRC the same way: no
	// texture is in it.  Off, retail's own textures and tiles are drawn under the Reforged look; the
	// model batches keep their own sheets.  Read before GlobalData exists, as DetailedModels is.
	{ "HDTextures",								OPT_WND( "CheckHDTextures" ), "GUI:HDTextures",
		OPTION_BOOL, APPLY_RESTART, 0, 1,
		get_m_hdTextures, set_m_hdTextures },

	// Who wears a health bar: everyone, everyone hurt, only the selection, or nobody.  Read every
	// frame by the drawable that is about to draw one, so changing it shows immediately.
	{ "HealthBars",								OPT_WND( "ComboBoxHealthBars" ), "GUI:HealthBars",
		OPTION_ENUM, APPLY_LIVE, 0, HEALTH_BAR_MODE_COUNT - 1,
		get_m_healthBarMode, set_m_healthBarMode },

	// What a health bar is coloured by: 0 the health, green through yellow to red as retail drew it,
	// 1 the owner's player colour.  On Options > Interface under Health Bars.  Read every frame by
	// Drawable::drawHealthBar, and a disabled unit keeps its blue either way.
	{ "HealthBarColors",					OPT_WND( "ComboBoxHealthBarColors" ), "GUI:HealthBarColors",
		OPTION_ENUM, APPLY_LIVE, 0, HEALTH_BAR_COLORS_COUNT - 1,
		get_m_healthBarColors, set_m_healthBarColors },

	// Where the in-game interface sits: 0 Classic, the bar along the bottom, shown as Reforged; 1 was
	// the Red Alert style sidebar and reads as 0 since 2026-12-12 (clampOptionValue); 2 the same bar
	// with the fork's pieces left off (HUD_LAYOUT_RETAIL, shown as Classic), 3 the Reforged bar with its
	// commands as a keyboard (HUD_LAYOUT_GRID, Key Grid).  The box lists 0, 2 and 3 (optionEntryOrder).
	// Read as the bar is laid out, so Accept builds the shell and the bar again, in a match too.
	// Every menu is fitted; MenuLayout, HudScale and the old InterfaceStyle are gone for good.  The
	// layout brings its keys too, Classic's or Key Grid's (set_m_hudLayout); HotkeyScheme
	// was a row of its own until 2026-11-16, and a line left from then is a key nothing reads.
	{ "HudLayout",								OPT_WND( "ComboBoxHudLayout" ), "GUI:HudLayout",
		OPTION_ENUM, APPLY_SHELL_REBUILD, 0, HUD_LAYOUT_COUNT - 1,
		get_m_hudLayout, set_m_hudLayout },

	// Grid Keys, Age of Empires IV's grid hotkeys (the owner's, 2026-11-27): every command button
	// pressed by where it stands.  Under Key Grid that is its place's letter (HOTKEY_SCHEME_GRID); on the
	// other layouts the bar's window slots, Q W E R T Y U over A S D F G H J (HotKeyManager's
	// commandBarGridKey, what Hotkeys.ini's CommandBarGrid block turns on too).  Off by default; the menu,
	// where the box stands on the Hotkeys page since 2026-12-22, ticks it when Key Grid is picked and
	// clears it when another layout is (OptionsMenuHotkeys.cpp).
	// After HudLayout, so both lines are read before the scheme is used.  Client only.
	{ "GridKeys",									OPT_WND( "CheckGridKeys" ), "GUI:GridKeys",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_gridKeys, set_m_gridKeys },

	// Building into a squad (the owner's, 2026-12-12: off by default): the group panel's build tray for
	// a squad picked by its number, Key Grid's squad deck and the phone's TEAM builds.  Off, a number
	// key only selects and every unit comes out into no squad (GroupPanel_queueUnit).  Client only.
	{ "GroupProduction",					OPT_WND( "CheckGroupProduction" ), "GUI:GroupProduction",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_groupProduction, set_m_groupProduction },

	// How wide the interface may spread, for either layout: the whole screen, or a centred 21:9 or
	// 16:9 area on a screen wider than that, the world still drawn edge to edge (HudAreaForScreen).
	{ "HudWidth",									OPT_WND( "ComboBoxHudWidth" ), "GUI:HudWidth",
		OPTION_ENUM, APPLY_SHELL_REBUILD, 0, HUD_WIDTH_COUNT - 1,
		get_m_hudWidth, set_m_hudWidth },

	// The phone's match controls: the twin thumbs or the desktop's Reforged bar with a finger as the
	// mouse (TOUCH_LAYOUT_*).  Shown under touch only, where HudLayout and HudWidth are not; Accept
	// builds the bar again, in a match too, and forcePhoneOptions puts PC's bar in force.  Client only.
	{ "TouchLayout",							OPT_WND( "ComboBoxTouchLayout" ), "GUI:TouchLayout",
		OPTION_ENUM, APPLY_SHELL_REBUILD, 0, TOUCH_LAYOUT_COUNT - 1,
		get_m_touchLayout, set_m_touchLayout },

	// Whose colour a player is drawn in.  Purely local: the match still agrees on the lobby's
	// colours and this only changes what this screen puts on top of them, so two people in the same
	// game can run different schemes.
	{ "PlayerColors",							OPT_WND( "ComboBoxPlayerColors" ), "GUI:PlayerColors",
		OPTION_ENUM, APPLY_LIVE, 0, PLAYER_COLOR_SCHEME_COUNT - 1,
		get_m_playerColorScheme, set_m_playerColorScheme },

	// The line from each selected unit to where it is going, with every point of a shift queue after
	// it.  The list is rebuilt from the units every frame, so turning it off takes the lines away at
	// once and turning it back on shows the orders already given.
	{ "OrderLines",								OPT_WND( "CheckOrderLines" ), "GUI:OrderLines",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_showOrderLines, set_m_showOrderLines },

	// The line from each aircraft in the air down to the ground under it.  Drawn fresh every frame, so
	// the box takes it away at once.  On by default, unlike the rows around it: the owner wants it seen
	// and left for the player who finds it noise to turn off.  No row in the quality table, it is not
	// a picture setting.
	{ "AircraftAltitudeLine",			OPT_WND( "CheckAircraftAltitudeLine" ), "GUI:AircraftAltitudeLine",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_aircraftAltitudeLine, set_m_aircraftAltitudeLine },

	// The glowing ring in its owner's colour under each selected unit, and the same line round a
	// selected building's footprint (W3DWaypointBuffer::takeSelectionRings, recordStructureOutline).
	// Drawn fresh every frame, so the box takes them away at once.  On by default like the altitude
	// line: the owner keeps them and leaves the player who finds them noise to turn them off.  Health
	// bars, order lines and the order target's red flash do not ask it.  Client only, no quality row.
	{ "SelectionOutlines",				OPT_WND( "CheckSelectionOutlines" ), "GUI:SelectionOutlines",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_selectionOutlines, set_m_selectionOutlines },

	// Units' paint with more colour and contrast than the ground under them.  The scene reads it for
	// every unit it draws, so the box shows at once.  Off under Classic graphics and -d3d9.  No quality
	// row: like the behind-buildings marker it is there to read the battlefield.
	{ "UnitContrast",							OPT_WND( "CheckUnitContrast" ), "GUI:UnitContrast",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_unitContrast, set_m_unitContrast },

	// The box in the top right corner: the match clock, the frame rates and, in a network game, the
	// connection.  Off, the superweapon timers move up into the corner it leaves.  A key of its own
	// and not ShowHudOverlay, which left this catalog on purpose: an Options.ini from before that
	// still says "no" under the old name.
	{ "ShowNetBox",								OPT_WND( "CheckNetBox" ), "GUI:NetBox",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_showNetBox, set_m_showNetBox },
	// The income beside the money on the command bar, over the last half minute: off, the default,
	// per second or per minute, the second for a supply line that reads "+2/s" either way at $135 a
	// minute (GitHub #15).  A new key: the launcher's old IncomeRate row counted 0 as per second,
	// and a line left from it stays a key nothing reads.  Client only, no quality row.
	{ "IncomeReadout",						OPT_WND( "ComboBoxIncomeReadout" ), "GUI:IncomeReadout",
		OPTION_ENUM, APPLY_LIVE, 0, INCOME_READOUT_COUNT - 1,
		get_m_incomeReadout, set_m_incomeReadout },

	// The radar's size, in percent of what the bar gives it.  It grows up and to the right from the
	// bar's bottom left corner, the rest of the bar staying as it is, so a map wider than the room
	// beside it is letterboxed as before.  ControlBar::update refits it when the value moves, so
	// Accept in a match shows it at once.  100 is the bar as it always was.  On Options > Interface.
	// Key Grid's deck stands beside its glass, so there the keys move right as the glass grows, and 200
	// is as much of double as there is room for (KeyGrid_glassForSize).
	{ "MinimapSize",							OPT_WND( "SliderMinimapSize" ), "GUI:MinimapSize",
		OPTION_INT, APPLY_LIVE, 100, 200,
		get_m_minimapSize, set_m_minimapSize },

	// The row of slots over a building that holds troops is drawn empty too: ten grey boxes over a
	// Barracks nobody is healing in.  Off, a building wears its slots only while somebody is inside.
	// Vehicles keep theirs either way, where an empty row is how much the transport carries.
	{ "EmptyBuildingPips",				OPT_WND( "CheckEmptyBuildingPips" ), "GUI:EmptyBuildingPips",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_showEmptyBuildingPips, set_m_showEmptyBuildingPips },

	// In a network game each ally's camera is a thin box of their colour on the minimap and their mouse
	// a dot.  Off, neither end happens: nothing is sent and nothing is drawn, so a player who does not
	// want to be watched turns it off on their own machine.  On by default at the owner's word.
	{ "AllyViews",								OPT_WND( "CheckAllyViews" ), "GUI:AllyViews",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_showAllyViews, set_m_showAllyViews },

	// Options > Interface > Notifications.  A Feed row leaves its plate out of the match feed, a Ping row
	// lets the ping arrive without its sound, mark and chat line staying.  All on, the game as it plays
	// without them; client only, so two players in one match can differ.
	{ "FeedDefeated",							OPT_WND( "CheckFeedDefeated" ), "GUI:NoticeDefeated",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedDefeated, set_FeedDefeated },
	{ "FeedBuilt",								OPT_WND( "CheckFeedBuilt" ), "GUI:NoticeBuilt",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedBuilt, set_FeedBuilt },
	{ "FeedReady",								OPT_WND( "CheckFeedReady" ), "GUI:NoticeReady",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedReady, set_FeedReady },
	{ "FeedFired",								OPT_WND( "CheckFeedFired" ), "GUI:NoticeFired",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedFired, set_FeedFired },
	{ "FeedPower",								OPT_WND( "CheckFeedPower" ), "GUI:NoticePower",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedPower, set_FeedPower },
	{ "FeedRank",									OPT_WND( "CheckFeedRank" ), "GUI:GraphPromotion",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedRank, set_FeedRank },
	{ "FeedHero",									OPT_WND( "CheckFeedHero" ), "GUI:NoticeHero",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedHero, set_FeedHero },
	{ "FeedCaptured",							OPT_WND( "CheckFeedCaptured" ), "GUI:NoticeCaptured",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedCaptured, set_FeedCaptured },
	{ "FeedBounty",								OPT_WND( "CheckFeedBounty" ), "GUI:NoticeBounty",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedBounty, set_FeedBounty },
	{ "FeedMoney",								OPT_WND( "CheckFeedMoney" ), "GUI:NoticeMoney",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedMoney, set_FeedMoney },
	{ "FeedBuilders",							OPT_WND( "CheckFeedBuilders" ), "GUI:NoticeBuilders",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_FeedBuilders, set_FeedBuilders },
	{ "PingLook",									OPT_WND( "CheckPingLook" ), "GUI:PingLook",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_PingLook, set_PingLook },
	{ "PingAttack",								OPT_WND( "CheckPingAttack" ), "GUI:PingAttack",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_PingAttack, set_PingAttack },
	{ "PingHelp",									OPT_WND( "CheckPingHelp" ), "GUI:PingHelp",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_PingHelp, set_PingHelp },
	{ "PingDefend",								OPT_WND( "CheckPingDefend" ), "GUI:PingDefend",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_PingDefend, set_PingDefend },
	{ "PingScout",								OPT_WND( "CheckPingScout" ), "GUI:PingScout",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_PingScout, set_PingScout },
	{ "PingEnemy",								OPT_WND( "CheckPingEnemy" ), "GUI:PingEnemy",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_PingEnemy, set_PingEnemy },
	{ "PingDanger",								OPT_WND( "CheckPingDanger" ), "GUI:PingDanger",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_PingDanger, set_PingDanger },
	{ "PingOnMyWay",							OPT_WND( "CheckPingOnMyWay" ), "GUI:PingOnMyWay",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_PingOnMyWay, set_PingOnMyWay },

	// A unit or building that takes damage lights up red for a blink, through the selection flash's
	// envelope (Drawable::updateDrawable watches the body's last damage frame).  Off by default, as
	// every row the fork adds.  Client only: logic never reads it, so two players in one match can
	// differ.  Not a graphics look, so Classic Graphics leaves it alone and it has no quality row.
	{ "HitFlash",									OPT_WND( "CheckHitFlash" ), "GUI:HitFlash",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_hitFlash, set_m_hitFlash },

	// The damage a hit did rises over the struck unit or building as a red figure, on the money text's
	// floating line (Drawable::updateDrawable gathers the body's health drop).  Off by default.  Client
	// only, like Hit Flash, and drawn only on ground the screen's player sees clear.
	{ "DamageNumbers",						OPT_WND( "CheckDamageNumbers" ), "GUI:DamageNumbers",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_damageNumbers, set_m_damageNumbers },

	// The targeting markers under the Reforged look: 0 the fork's per-power ground markers, the default,
	// 1 EA's own circles and decals, which also leaves the markers' 11 MB sheet unloaded
	// (InGameUI::groundMarkersOn, W3DGroundMarkers_take).  The Classic look always draws EA's.  Client only.
	{ "TargetMarkers",						OPT_WND( "ComboBoxTargetMarkers" ), "GUI:TargetMarkers",
		OPTION_ENUM, APPLY_LIVE, 0, TARGET_MARKERS_COUNT - 1,
		get_m_classicTargetMarkers, set_m_classicTargetMarkers },

	// The badge over a building that is building: the cameo of what it makes, how far along, and "x8"
	// for eight of it in a row (Drawable::drawProductionBadge).  0 Reforged, the default at the owner's
	// word (2026-12-21): off in the Classic game (no Options.ini) and under the Classic bar; 1 always; 2 off.
	{ "ProductionBadge",					OPT_WND( "ComboBoxProductionBadge" ), "GUI:ProductionBadge",
		OPTION_ENUM, APPLY_LIVE, 0, PRODUCTION_BADGE_COUNT - 1,
		get_m_productionBadge, set_m_productionBadge },

	// The idle worker key and buttons centre the camera on the worker they pick, every press, on every
	// layout (InGameUI::selectNextIdleWorker reads it).  On by default: that is the original game, and
	// off is the fork's camera-stays-put, which Classic's bar still overrides.  Client only, no quality row.
	{ "IdleWorkerCamera",					OPT_WND( "CheckIdleWorkerCamera" ), "GUI:IdleWorkerCamera",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_idleWorkerCamera, set_m_idleWorkerCamera },

	// Which language the words are in.  English is the string table the game shipped with, and every
	// other entry is a translation laid over it, so a line the translation lacks stays English.  The
	// table is built once while the game starts: a new language is on screen from the next launch.
	// Purely local, like the colours above - two players in one match can read it in two languages.
	{ "TextLanguage",							OPT_WND( "ComboBoxLanguage" ), "GUI:Language",
		OPTION_ENUM, APPLY_RESTART, 0, TEXT_LANGUAGE_COUNT - 1,
		get_m_textLanguage, set_m_textLanguage },

	// The Effects page.  These four sat in GameData.ini with no control, all off.  Each is read when the
	// thing that casts the shadow is made (fillShadowInfoFromTemplate, promoteSkinShadowToVolume), so a
	// change shows on the next map rather than on the units already standing there - except smoke
	// clouds, which ask every frame.
	{ "UseShadowVolumesForSkins",	OPT_WND( "CheckInfantryShadows" ), "GUI:InfantryShadows",
		OPTION_BOOL, APPLY_NEXT_MAP, 0, 1,
		get_m_useShadowVolumesForSkins, set_m_useShadowVolumesForSkins },

	{ "ShadowsForProjectiles",		OPT_WND( "CheckProjectileShadows" ), "GUI:ProjectileShadows",
		OPTION_BOOL, APPLY_NEXT_MAP, 0, 1,
		get_m_shadowsForProjectiles, set_m_shadowsForProjectiles },

	{ "ShadowsForProps",					OPT_WND( "CheckPropShadows" ), "GUI:PropShadows",
		OPTION_BOOL, APPLY_NEXT_MAP, 0, 1,
		get_m_shadowsForProps, set_m_shadowsForProps },

	{ "ShadowsForParticles",			OPT_WND( "CheckParticleShadows" ), "GUI:ParticleShadows",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_shadowsForParticles, set_m_shadowsForParticles },

	// Smoke and dust in the sun's map: a cloud shades the ground, the units and the smoke behind it
	// by how thick it is, and darkens on its own far side.  Read by the shadow pass every frame.  On
	// Options > Effects; -novolumetricsmoke turns it off for a run.
	{ "VolumetricSmokeShadows",		OPT_WND( "CheckVolumetricSmoke" ), "GUI:VolumetricSmoke",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_volumetricSmokeShadows, set_m_volumetricSmokeShadows },

	// The shadows of passing clouds scrolled over the terrain.  It used to belong to the detail
	// preset, which turned it off at Low and gave no other way to; now applying a preset leaves it
	// alone and GameData.ini's Yes holds until Options.ini says otherwise.  The terrain asks every
	// frame.  Its control is EA's CheckCloudShadows: the quality slider sets it like any other box, and
	// the menu reads it by hand and saves it at every detail level.
	{ "UseCloudMap",							"", "",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_useCloudMap, set_m_useCloudMap },

	// Classic or Reforged light.  Reforged rebalances each map's lights as the map loads (so a change
	// shows on the next map), deepens the sun's shadow to match and grades the Direct3D 11 picture,
	// which follows the setting every frame.  ClassicGraphics forces Classic.  On Options > Graphics;
	// -lighting picks it for one run.
	{ "LightingStyle",						OPT_WND( "ComboBoxLightingStyle" ), "GUI:LightingStyle",
		OPTION_ENUM, APPLY_NEXT_MAP, 0, LIGHTING_STYLE_COUNT - 1,
		get_m_lightingStyle, set_m_lightingStyle },

	// Smoke lit by the fire beside it.  On Options > Effects; -nosmokefirelight turns it off for a run.
	{ "SmokeFireLighting",				OPT_WND( "CheckSmokeFireLighting" ), "GUI:SmokeFireLighting",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_smokeFireLighting, set_m_smokeFireLighting },

	// The fork's smoke-trailing blast fragments.  Off, every system marked ExplosionDebrisTrail in
	// ParticleSystemReforged.ini is destroyed as it is made, which leaves the retail explosions.  On
	// Options > Effects.
	{ "DebrisTrails",							OPT_WND( "CheckDebrisTrails" ), "GUI:DebrisTrails",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_explosionDebrisTrails, set_m_explosionDebrisTrails },

	// Three Direct3D 11 looks, all off by default; the menu greys them under -d3d9.  Warm light is a
	// low late afternoon sun put into each map's lights as the map loads (WorldHeightMap), so it waits
	// for the next map, and a light still haze over low ground, pushed every frame
	// (W3DShaderManager).  Team glow marks a house colour mesh as it is recoloured for its side,
	// which happens as a map's models are made.  On Options > Graphics.
	{ "MapLight",									OPT_WND( "CheckMapLight" ), "GUI:MapLight",
		OPTION_BOOL, APPLY_NEXT_MAP, 0, 1,
		get_m_mapLight, set_m_mapLight },

	{ "TeamGlow",									OPT_WND( "CheckTeamGlow" ), "GUI:TeamGlow",
		OPTION_BOOL, APPLY_NEXT_MAP, 0, 1,
		get_m_teamGlow, set_m_teamGlow },

	// Foam, a shore band and the sun's shadow on rivers and lakes; the water asks every frame.  Off
	// under Classic graphics too.  On Options > Effects beside Soft Shorelines.
	{ "WaterFoam",								OPT_WND( "CheckWaterFoam" ), "GUI:WaterFoam",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_waterFoam, set_m_waterFoam },

	// The ground's plants, five steps (OptionsCatalog.h, FOLIAGE_QUALITY_*); the tree pass draws them
	// every frame and reads the step as it does.  Client only.  Off under Classic graphics; under -d3d9
	// it stays set, draws nothing, and the menu greys it.  A file from before the step holds the four
	// boxes it replaced (loadOptionsFromPreferences).
	{ "FoliageQuality",						OPT_WND( "ComboBoxFoliageQuality" ), "GUI:FoliageQuality",
		OPTION_ENUM, APPLY_LIVE, 0, FOLIAGE_QUALITY_COUNT - 1,
		get_foliageQuality, set_foliageQuality },

	// The ground's tiles lit by the map's sun as relief made from their own pixels as the map loads,
	// and the higher texel winning where two textures blend (TERRAIN_RELIEF_SAMPLING).  Read by the
	// terrain draw every frame; rides on the ground's sun per pixel, so Direct3D 11 only and off under
	// Classic graphics, greyed under -d3d9.  On Options > World beside Ground Foliage.
	{ "TerrainRelief",						OPT_WND( "CheckTerrainRelief" ), "GUI:TerrainRelief",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_terrainRelief, set_m_terrainRelief },

	// Snow lying in drifts over the ground a map's author painted with snow, tracks pressed through it by
	// what drives and walks, filled again by the snow that falls (TerrainSnow.h, TERRAIN_SNOW_FUNCTIONS).
	// Read by the terrain draw every frame; rides on the ground's sun per pixel as Ground Relief does.
	// Client only.  On by default like KeepWrecks, and nothing under Classic graphics or -d3d9.  On
	// Options > World beside Weather.  No quality slider row: too cheap to be worth a step.
	{ "SnowCover",								OPT_WND( "CheckSnowCover" ), "GUI:SnowCover",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_snowCover, set_m_snowCover },

	// A dying soldier goes limp and falls by the last hit instead of playing his death animation.
	// W3DRagdoll asks at each death, so a switch mid-match reaches the next one and a body already
	// falling finishes.  Client only: the logic never reads it, and the dead object is the same with
	// it on or off.  Off under Classic graphics; -ragdoll turns it on for a run over both.  Either
	// renderer.  On Options > Display beside Ground Foliage.  No quality slider row: it is a taste,
	// a few microseconds of CPU a body, not a picture's price.
	{ "Ragdoll",									OPT_WND( "CheckRagdoll" ), "GUI:Ragdoll",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_ragdoll, set_m_ragdoll },

	// The hulk of a destroyed vehicle and the ruin of a fallen building lie until driven through or built
	// on (KeptWreck.h).  Asked every pass, so a switch mid-match clears the field.  Client only.  On by
	// default at the owner's word, and nothing under Classic graphics or -d3d9, so the Classic game is
	// still retail's.  On Options > World.  No quality slider row: a taste, as Ragdoll is.
	{ "KeepWrecks",								OPT_WND( "CheckKeepWrecks" ), "GUI:KeepWrecks",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_keepWrecks, set_m_keepWrecks },

	// Craters and a building's stain on the terrain, fading over minutes, and darker treads.  The
	// scorch buffer asks every draw.  Off under Classic graphics and -d3d9.  On Options > Effects.
	{ "GroundMarks",							OPT_WND( "CheckGroundMarks" ), "GUI:GroundMarks",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_groundMarks, set_m_groundMarks },

	// Burning buildings, wrecks and blasts as flickering point lights on the ground, walls and units.
	// The particle draw asks every frame.  Off under Classic graphics and -d3d9, which light nothing
	// per pixel.  On Options > Effects.
	{ "Firelight",								OPT_WND( "CheckFirelight" ), "GUI:Firelight",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_firelight, set_m_firelight },

	// Models take the map's ambient from the sky above and the ground below instead of evenly.  The
	// scene hands it to the backend every frame.  Off under Classic graphics and -d3d9.  On Options > Effects.
	{ "HemiAmbient",							OPT_WND( "CheckHemiAmbient" ), "GUI:HemiAmbient",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_hemiAmbient, set_m_hemiAmbient },

	// Corners and the ground under what stands on it darken.  The scene reads it every frame.  Off under
	// Classic graphics and -d3d9.  On Options > Effects.
	{ "AmbientOcclusion",					OPT_WND( "CheckAmbientOcclusion" ), "GUI:AmbientOcclusion",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_ambientOcclusion, set_m_ambientOcclusion },

	// Sunlight caught in a low dust layer between buildings and trees, and a glare toward the sun's
	// bearing, marched against the sun's shadow map.  W3DShaderManager pushes it every frame, and no sim
	// reads it.  Off under Classic graphics and -d3d9, which draw no sun map.  On Options > Display, under
	// Picture: every column of Graphics and Effects is full.
	{ "SunShafts",								OPT_WND( "ComboBoxSunShafts" ), "GUI:SunShafts",
		OPTION_ENUM, APPLY_LIVE, 0, SUN_SHAFTS_LEVEL_COUNT - 1,
		get_m_sunShafts, set_m_sunShafts },

	// Rain, blowing sand or snow by the map's ground, and a wind on trees and smoke.  Read every frame, and
	// no sim reads it, so two players may differ.  Off under Classic graphics and -d3d9.  On Options > Effects.
	{ "Weather",							OPT_WND( "CheckWeather" ), "GUI:Weather",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_weatherEffects, set_m_weatherEffects },

	// A splash and rings where a blast or a falling body meets water: W3DGameClient::splashInWater makes
	// particle systems, and no sim reads them.  Off under Classic graphics, -d3d9 and Modern water.  On
	// Options > Effects.
	{ "WaterSplashes",						OPT_WND( "CheckWaterSplashes" ), "GUI:WaterSplashes",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_waterSplashes, set_m_waterSplashes },

	// The far ground fades toward the horizon and what the frame left empty takes a sky.  Read every frame,
	// and no sim reads it.  Off under Classic graphics and -d3d9.  On Options > Graphics, under Warm Light:
	// Effects is full.
	{ "Atmosphere",								OPT_WND( "CheckAtmosphere" ), "GUI:Atmosphere",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_atmosphere, set_m_atmosphere },

	// Buildings break where they are hit and come down in pieces (W3DFractureDraw), under every look and
	// device; what has no pieces sinks, under Reforged on Direct3D 11 (StructureCollapse.cpp).  Asked at
	// each hit, no sim reads it, and a load with it off cuts nothing.  On by default, and no quality slider
	// row, so no preset takes it away.  The windows and strings keep the name of the sinking alone; the
	// key does not, because every Options.ini of that time says StructureCollapse = no.  On Options >
	// Graphics, under World & Effects.
	{ "BuildingsBreakApart",			OPT_WND( "CheckStructureCollapse" ), "GUI:StructureCollapse",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_structureCollapse, set_m_structureCollapse },

	// Models drawn between their last two logic ticks on a display faster than the logic; a display no
	// faster than the logic shows no change.  On by default while the logic ticks slower than 60 a second
	// (GlobalData.cpp).  Read every picture by W3DDisplay's smoothMotionBegin, and no sim reads it.  The
	// key is the one the launcher offered once; a line it left behind is the player's choice.
	// -nosmoothmotion and -smoothmotion beat it for a run.  On Options > Display, under Picture.
	{ "SmoothMotion",							OPT_WND( "CheckSmoothMotion" ), "GUI:SmoothMotion",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_smoothMotion, set_m_smoothMotion },

	// What passes white keeps its colour on the way to the eight bit screen; no HDR monitor output.  The
	// post chain is told every frame.  Classic graphics has no half float scene and -d3d9 no chain.  On
	// Options > Effects.
	{ "InternalHdr",							OPT_WND( "CheckInternalHdr" ), "GUI:InternalHdr",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_internalHdr, set_m_internalHdr },

	// The air over fire, along laser beams and behind missile exhaust shimmers, at the strength the
	// HEAT_HAZE_*, HEAT_BEAM_* and HEAT_EXHAUST_* constants in W3DParticleSys.cpp give.  The particle draw
	// reads it every frame, and no sim reads it.  Off under Classic graphics and -d3d9; -heathaze turns it
	// on for a run.  On Options > Display, under Picture: every column of Graphics and Effects is full.
	{ "HeatHaze",									OPT_WND( "CheckHeatHaze" ), "GUI:HeatHaze",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_heatHaze, set_m_heatHaze },

	// The rebuilt models switch to lighter levels of detail as they grow small on the screen
	// (chooseLODByScreenSize in W3DScene.cpp, every frame); on, every model draws its full level at any
	// distance.  Retail models have one level and Classic graphics mounts no other, so neither changes.
	// No sim reads it.  On Options > Display, in the Models group beside Detailed Models: every column of
	// Graphics and Effects is full.
	{ "FullDetailAtDistance",			OPT_WND( "CheckFullDetailAtDistance" ), "GUI:FullDetailAtDistance",
		OPTION_BOOL, APPLY_LIVE, 0, 1,
		get_m_fullDetailAtDistance, set_m_fullDetailAtDistance },

	// The size of the sun's depth map.  The shadow pass asks for it every frame and the backend makes
	// the map again when the size changes, so a new level shows on the next frame.  On Options >
	// Effects.  Classic graphics and -d3d9 draw no map at all.
	{ "ShadowQuality",						OPT_WND( "ComboBoxShadowQuality" ), "GUI:ShadowQuality",
		OPTION_ENUM, APPLY_LIVE, 0, SHADOW_QUALITY_COUNT - 1,
		get_m_shadowQuality, set_m_shadowQuality },

	// -smoke and -particlebounce as settings.  Both are spent on the particle system templates while
	// the particle manager starts, so they wait for the next launch.  The command line is parsed after
	// this catalog loads, so either switch still wins for the one run it is given.
	{ "Smoke",										OPT_WND( "ComboBoxSmoke" ), "GUI:Smoke",
		OPTION_ENUM, APPLY_RESTART, 0, SMOKE_LEVEL_COUNT - 1,
		get_smokeLevel, set_smokeLevel },

	{ "ParticleBounce",						OPT_WND( "CheckParticleBounce" ), "GUI:ParticleBounce",
		OPTION_BOOL, APPLY_RESTART, 0, 1,
		get_m_particleGroundBounce, set_m_particleGroundBounce },

	// Where the Performance / Quality slider stands.  The slider fills in the other controls and each
	// of them saves itself; a detail preset puts it on the preset's step whatever this says.  Under
	// Custom, GameLODManager takes the Direct3D 11 particle ring, which has no control, from the
	// preset at or below this step.
	{ "GraphicsQuality",					OPT_WND( "SliderGraphicsQuality" ), "GUI:GraphicsQuality",
		OPTION_INT, APPLY_LIVE, 0, GRAPHICS_QUALITY_STEPS - 1,
		get_m_graphicsQuality, set_m_graphicsQuality },

	{ NULL, NULL, NULL, OPTION_BOOL, APPLY_LIVE, 0, 0, NULL, NULL }
};

const Int TheOptionCatalogCount = (sizeof( TheOptionCatalog ) / sizeof( TheOptionCatalog[ 0 ] )) - 1;

//-----------------------------------------------------------------------------
// The Performance / Quality slider, described in OptionsCatalog.h.
//
// Rows run from the cheapest setting to the dearest, and a row's values climb from step 0 to step
// 10: the column a row first rises in is where the slider starts paying for it.  A column is what the
// menu fills in, and saves: a preset named in Options.ini or picked for a first run sets only the
// GameLOD fields (applyGraphicsQualityStep), so a row with no line stays at GlobalData's off.  costMs is the one
// place the price is written down: Direct3D 11 GPU milliseconds a frame saved by turning that one
// setting from its best to its cheapest with everything else at its best, in a 900 unit four-army
// fight at 1920x1080 on a GeForce RTX 2060 (2026-10-25).  Anything under the 0.15 ms the baselines
// wandered by is written 0.  The detail presets sit on steps 0, 4, 7 and 10, so the column under
// Low, Medium, High or Ultra is that preset.
//
// The free rows all come on by step 3, except those that draw into the sun's shadow map: they come
// on with cast shadows at step 5, since the map is not drawn without them.  Never Lower Detail is
// free on a card that holds its frame rate and is what saves one that does not, so it waits for
// Ultra.  Multisampling cost nothing measurable under Direct3D 9 at 8x on this card; its Direct3D
// 11 price was never swept, so the row still rises through the middle.  Under Direct3D 9
// MapLight, TeamGlow and WaterFoam are greyed and the slider leaves them; the shadow map and the
// volumetric clouds are the other renderers' alone.
//
// The looks of 2026-10-31 all rise above High, so High stays the picture the Classic box's untick has
// always given.  Their costs are GPU means past frame 600, on against off in two pairs on
// trailer chaos (water splashes on constant shelling), rows under 0.15 ms again written 0.  Weather
// and Atmosphere change a map's mood, and Atmosphere and Firelight still carry faults listed in
// docs/plans/TODO.md, so those two wait for Ultra.
//
// Trees have no row: GameLogic reads the setting as a map loads, so it stays with the memory test
// as EA had it and a preset never turns them off.  The behind-buildings marker has none either; it
// is there to read the battlefield, not to cost frame time.  Water style has none: the fight above
// had no sea, so Modern water read as free, and v3.4.0 gave it to every preset from Medium up and
// to every Options.ini without the key.  The main menu's shell map is mostly sea, and there the
// same card spent 11 to 45 ms a pass against 3.3 to 6 ms with Classic water.  It stays the opt-in
// GlobalData's constructor makes it.
//-----------------------------------------------------------------------------
const Int TheGraphicsQualityAnchors[] = { 0, 4, 7, 10 };

const GraphicsQualityRow TheGraphicsQualityTable[] =
{
	// control, cost, step:			 0     1     2     3     4     5     6     7     8     9    10
	{ "ComboBoxLightingStyle",	0.0f,  {    0,    1,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckGroundLighting",		0.0f,  {    0,    1,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckSmoothWater",				0.0f,  {    0,    1,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckCloudShadows",			0.0f,  {    0,    1,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckExtraAnimations",		0.0f,  {    0,    1,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckHeatEffects",				0.0f,  {    0,    1,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckTreeSway",					0.0f,  {    0,    1,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "Check2DShadows",					0.0f,  {    0,    0,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckProjectileShadows",	0.0f,  {    0,    0,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckDebrisTrails",			0.0f,  {    0,    0,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckSmokeFireLighting",	0.0f,  {    0,    0,    1,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckTeamGlow",					0.0f,  {    0,    0,    0,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckWaterFoam",					0.0f,  {    0,    0,    0,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "ComboBoxCloudStyle",			0.0f,  {    0,    0,    0,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckParticleBounce",		0.0f,  {    0,    0,    0,    1,    1,    1,    1,    1,    1,    1,    1 } },
	{ "CheckInfantryShadows",		0.0f,  {    0,    0,    0,    0,    0,    1,    1,    1,    1,    1,    1 } },
	{ "CheckVolumetricSmoke",		0.0f,  {    0,    0,    0,    0,    0,    1,    1,    1,    1,    1,    1 } },
	{ "ComboBoxMSAA",						0.0f,  {    0,    0,    0,    0,    0,    1,    1,    2,    2,    3,    3 } },
	{ "CheckNoDynamicLOD",			0.0f,  {    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    1 } },
	{ "CheckInternalHdr",				0.0f,  {    0,    0,    0,    0,    0,    0,    0,    0,    1,    1,    1 } },
	{ "CheckHemiAmbient",				0.0f,  {    0,    0,    0,    0,    0,    0,    0,    0,    1,    1,    1 } },
	// 3.395 ms GPU off (3.39 to 3.41), 3.54 on (3.53 to 3.56), median of six interleaved pairs on the
	// sweep's fight (2026-12-04), so 0.145 written 0.15.  Ultra only, beside the other 0.15 row, for the
	// faults docs/plans/TODO.md still lists (shader cache, structures a script makes).  That was the Low
	// step alone; Medium to Ultra (Generals Modernized's layers by Richard Louie Orilla, and the lush
	// layer) are unmeasured, so only the slider's top steps climb them and High stays without
	{ "ComboBoxFoliageQuality",	0.15f, {    0,    0,    0,    0,    0,    0,    0,    0,    1,    3,    4 } },
	// a prototype of 2026-11-27, so above High until the owner has played it.  Scene GPU means, two
	// pairs at 1920x1080 windowed -noFPSLimit, RTX 2060: Golden Oasis 1.445 off, 1.372 on; Alpine
	// Assault 0.696 off, 0.722 on, inside the baselines' wander
	{ "CheckTerrainRelief",			0.0f,  {    0,    0,    0,    0,    0,    0,    0,    0,    1,    1,    1 } },
	{ "ComboBoxTextureFilter",	0.1f,  {    0,    1,    2,    2,    2,    2,    2,    2,    2,    2,    2 } },
	{ "ComboBoxBloom",					0.1f,  {    0,    1,    2,    2,    2,    2,    2,    2,    2,    2,    2 } },
	{ "SliderAnisotropy",				0.1f,  {    2,    4,    8,   16,   16,   16,   16,   16,   16,   16,   16 } },
	{ "CheckParticleShadows",		0.15f, {    0,    0,    0,    0,    0,    0,    0,    1,    1,    1,    1 } },
	// 1.81 against 1.98 ms GPU in two pairs on the sweep's fight from a far camera (2026-11-21,
	// experiments/proofs/2026-11-21/lod-bridges/cost.ps1); the lighter levels are what a slow card's far
	// camera is saved by, so it waits for Ultra
	{ "CheckFullDetailAtDistance", 0.15f, {   0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    1 } },
	{ "LowResSlider",						0.2f,  {    1,    2,    2,    2,    2,    2,    2,    2,    2,    2,    2 } },
	{ "CheckPropShadows",				0.2f,  {    0,    0,    0,    0,    0,    0,    1,    1,    1,    1,    1 } },
	{ "CheckWaterSplashes",			0.2f,  {    0,    0,    0,    0,    0,    0,    0,    0,    1,    1,    1 } },
	{ "CheckAtmosphere",				0.2f,  {    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    1 } },
	{ "ComboBoxShadowQuality",	0.25f, {    0,    0,    0,    0,    0,    0,    1,    1,    1,    2,    2 } },
	// from the DX11 GPU frame lines at 1920x1080 with -noFPSLimit, on against off: about 0.1 ms in a
	// normal match (0.08 to 0.13), 0.2 to 0.4 in a fire-heavy one (0.07 to 0.55 at the ends)
	{ "CheckHeatHaze",					0.25f, {    0,    0,    0,    0,    0,    0,    0,    0,    1,    1,    1 } },
	{ "CheckAmbientOcclusion",	0.3f,  {    0,    0,    0,    0,    0,    0,    0,    0,    1,    1,    1 } },
	{ "CheckMapLight",					0.35f, {    0,    0,    0,    0,    0,    0,    0,    0,    1,    1,    1 } },
	// about 0.4 ms GPU at 1920x1080 in the filmed rounds of 2026-11-22, from the DX11 GPU frame
	// lines on against off; Low above High, High at Ultra, and nothing without the sun's map from step 5
	{ "ComboBoxSunShafts",			0.4f,  {    0,    0,    0,    0,    0,    0,    0,    0,    1,    1,    2 } },
	{ "CheckFirelight",					0.4f,  {    0,    0,    0,    0,    0,    0,    0,    0,    0,    0,    1 } },
	// 0.10 ms: four pairs on trailer chaos 2026-11-29, +0.05 to +0.19 (the 0.79 and 0.33 of 2026-11-01 were load)
	{ "CheckGroundMarks",				0.10f, {    0,    0,    0,    0,    0,    0,    0,    0,    0,    1,    1 } },
	{ "CheckWeather",						0.65f, {    0,    0,    0,    0,    0,    0,    0,    0,    0,    1,    1 } },
	// entries: Off is the box's first, and no step takes the smoke away; Original to Thick at 9
	{ "ComboBoxSmoke",					0.75f, {    1,    1,    1,    1,    1,    1,    1,    1,    1,    2,    2 } },
	// Low 5k, Medium 100k, High 500k, Ultra 1M
	{ "ParticleCapSlider",			1.6f,  { 5000, 5000, 25000, 50000, 100000, 200000, 350000, 500000, 650000, 800000, 1000000 } },
	// the shadow map's whole cost: the scene 4.06 to 2.14 ms and the shadow pass 0.6 to 0
	{ "Check3DShadows",					2.5f,  {    0,    0,    0,    0,    0,    1,    1,    1,    1,    1,    1 } },
	// SDL water quality choices. The reflection mode remains the player's chosen look.
	{ "CheckWaterReflectionEnabled",		0.0f, {    0,    0,    0,    0,    1,    1,    1,    1,    1,    1,    1 } },
	{ "ComboBoxWaterRefractionQuality",	0.0f, {    2,    1,    1,    1,    1,    1,    0,    0,    0,    0,    0 } },
	{ "ComboBoxWaterFftResolution",			0.0f, {    0,    0,    0,    0,    0,    0,    0,    1,    1,    1,    1 } },
	{ "ComboBoxWaterReflectionDetail",	0.0f, {    0,    0,    0,    0,    0,    0,    0,    1,    1,    1,    1 } },
};

const Int TheGraphicsQualityTableCount = sizeof( TheGraphicsQualityTable ) / sizeof( TheGraphicsQualityTable[ 0 ] );

//-----------------------------------------------------------------------------
const GraphicsQualityRow *findGraphicsQualityRow( const char *control )
{
	for( Int i = 0; i < TheGraphicsQualityTableCount; ++i )
		if( strcmp( TheGraphicsQualityTable[ i ].control, control ) == 0 )
			return &TheGraphicsQualityTable[ i ];

	return NULL;
}

//-----------------------------------------------------------------------------
const OptionDef *findOptionDef( const char *iniKey )
{
	for( Int i = 0; i < TheOptionCatalogCount; ++i )
		if( strcasecmp( TheOptionCatalog[ i ].iniKey, iniKey ) == 0 )
			return &TheOptionCatalog[ i ];

	return NULL;
}

//-----------------------------------------------------------------------------
Bool isModernWaterOption( const OptionDef& def )
{
	return strcmp( def.iniKey, "WaterReflection" ) == 0
		|| strcmp( def.iniKey, "WaterReflectionEnabled" ) == 0
		|| strcmp( def.iniKey, "WaterFftResolution" ) == 0
		|| strcmp( def.iniKey, "WaterRefractionQuality" ) == 0
		|| strcmp( def.iniKey, "WaterReflectionDetail" ) == 0
		|| strcmp( def.iniKey, "MapAwareWaveHeading" ) == 0
		|| strcmp( def.iniKey, "CleanFftWater" ) == 0
		|| strcmp( def.iniKey, "UnderwaterClarity" ) == 0;
}

//-----------------------------------------------------------------------------
Int clampOptionValue( const OptionDef& def, Int value )
{
	if( value < def.lo )
		return def.lo;
	if( value > def.hi )
		value = def.hi;
	// the phone's 30 is no row of the desktop's box: a file a phone wrote shows and caps at the box's
	// last row, 60, so the box never opens on a blank entry
	if( value >= FRAME_RATE_LIMIT_30 && !( TheGlobalData && TheGlobalData->m_touchControls )
		&& strcmp( def.iniKey, "FrameRateLimit" ) == 0 )
		return FRAME_RATE_LIMIT_60;
	// 1 was the Red Alert style sidebar, gone on 2026-12-12: its player opens on the Reforged bar
	if( value == HUD_LAYOUT_REMOVED_SIDEBAR && strcmp( def.iniKey, "HudLayout" ) == 0 )
		return HUD_LAYOUT_CLASSIC;
	return value;
}

//-----------------------------------------------------------------------------
/** Read one stored string.
	*
	* The option getters this replaces tested `strcasecmp(s, "yes") == 0` and called everything else
	* false, so a hand-edited `ZoomToCursor = true` silently did nothing.  UserPreferences::getBool
	* has always been the lenient one; the catalog follows it.  Writing still produces "yes"/"no". */
static Int parseOptionValue( const OptionDef& def, const AsciiString& stored )
{
	if( def.kind == OPTION_BOOL )
	{
		const char *s = stored.str();
		const Bool on = strcasecmp( s, "yes" ) == 0
									|| strcasecmp( s, "true" ) == 0
									|| strcasecmp( s, "on" ) == 0
									|| strcasecmp( s, "y" ) == 0
									|| strcasecmp( s, "t" ) == 0
									|| strcasecmp( s, "1" ) == 0;
		return on ? 1 : 0;
	}

	// a layout gone from the list (the plain Reforged one was 3 for an afternoon) is the default bar,
	// not whichever layout happens to be last
	const Int number = atoi( stored.str() );
	if( strcmp( def.iniKey, "HudLayout" ) == 0 && ( number < def.lo || number > def.hi ) )
		return def.lo;
	return clampOptionValue( def, number );
}

//-----------------------------------------------------------------------------
Bool parseOptionText( const OptionDef& def, const char *text, Int *value )
{
	if( def.kind == OPTION_BOOL )
	{
		// off and on in pairs, so a word's index modulo two is its value
		static const char *const TheBoolWords[] = { "no", "yes", "false", "true", "off", "on", "n", "y", "f", "t", "0", "1" };
		for( Int i = 0; i < (Int)( sizeof( TheBoolWords ) / sizeof( TheBoolWords[ 0 ] ) ); ++i )
		{
			if( strcasecmp( text, TheBoolWords[ i ] ) == 0 )
			{
				*value = i % 2;
				return TRUE;
			}
		}
		return FALSE;
	}

	char *end;
	const long number = strtol( text, &end, 10 );
	if( end == text || *end != '\0' || number < def.lo || number > def.hi )
		return FALSE;

	*value = (Int)number;
	return TRUE;
}

//-----------------------------------------------------------------------------
AsciiString formatOptionValue( const OptionDef& def, Int value )
{
	if( def.kind == OPTION_BOOL )
		return AsciiString( value ? "yes" : "no" );

	AsciiString out;
	out.format( "%d", clampOptionValue( def, value ) );
	return out;
}

//-----------------------------------------------------------------------------
/** The catalog row a quality table row sets, or -1 for a GameLOD field, which the preset sets itself. */
static Int graphicsQualityOptionIndex( const GraphicsQualityRow &row )
{
	AsciiString widget;
	widget.format( OPT_WND( "%s" ), row.control );
	for( Int i = 0; i < TheOptionCatalogCount; ++i )
	{
		if( strcmp( TheOptionCatalog[ i ].widgetName, widget.str() ) == 0 )
			return i;

		// EA's cloud shadow box is read by the menu by hand, so its catalog row names no control
		if( strcmp( row.control, "CheckCloudShadows" ) == 0 && strcmp( TheOptionCatalog[ i ].iniKey, "UseCloudMap" ) == 0 )
			return i;
	}

	return -1;
}

//-----------------------------------------------------------------------------
Bool graphicsQualityRowIsReforged( const GraphicsQualityRow &row )
{
	return graphicsQualityOptionIndex( row ) >= 0 && strcmp( row.control, "CheckCloudShadows" ) != 0;
}

//-----------------------------------------------------------------------------
OptionsFlowResult optionsFlow( OptionsFlowItem *items, Int count, const OptionsFlowMetrics &m, Int scroll )
{
	OptionsFlowResult out;
	out.contentHeight = 0;
	out.maxScroll = 0;
	out.end = m.top;

	// a head stands only over a row that does
	for( Int i = 0; i < count; ++i )
	{
		if( items[ i ].kind != OPTIONS_FLOW_HEAD )
			continue;
		Bool any = FALSE;
		for( Int j = i + 1; j < count && items[ j ].kind != OPTIONS_FLOW_HEAD; ++j )
			any = any || items[ j ].shown;
		items[ i ].shown = any;
	}

	// what the page holds without its faders, then the faders take the rest, never under faderMin
	Int fixed = 0;
	Bool firstHead = TRUE;
	Bool anyFader = FALSE;
	for( Int i = 0; i < count; ++i )
	{
		if( !items[ i ].shown )
			continue;
		if( items[ i ].kind == OPTIONS_FLOW_HEAD )
		{
			if( !firstHead )
				fixed += m.groupGap;
			firstHead = FALSE;
		}
		if( items[ i ].kind == OPTIONS_FLOW_FADER )
			anyFader = TRUE;
		else if( !items[ i ].beside )
			fixed += items[ i ].height;
	}
	const Int body = m.bottom - m.top;
	const Int faderHeight = anyFader ? max( m.faderMin, body - fixed ) : 0;
	out.contentHeight = fixed + faderHeight;
	const Bool scrolls = out.contentHeight > body;
	// scrolled to its foot, the last item stands on the body's foot
	out.maxScroll = scrolls ? out.contentHeight - body : 0;
	scroll = max( 0, min( scroll, out.maxScroll ) );

	Int y = m.top - scroll;
	Int lastFoot = m.top;
	firstHead = TRUE;
	Bool faderRowDone = FALSE;
	Int faderTop = 0;
	for( Int i = 0; i < count; ++i )
	{
		OptionsFlowItem &item = items[ i ];
		item.top = -1;
		item.offset = 0;
		item.drawnHeight = item.kind == OPTIONS_FLOW_FADER ? faderHeight : item.height;
		if( !item.shown )
			continue;
		if( item.kind == OPTIONS_FLOW_HEAD )
		{
			if( !firstHead )
				y += m.groupGap;
			firstHead = FALSE;
		}
		Int at = y;
		if( item.kind == OPTIONS_FLOW_FADER )
		{
			// the faders stand side by side in one band
			if( !faderRowDone )
			{
				faderTop = y;
				y += faderHeight;
				faderRowDone = TRUE;
			}
			at = faderTop;
		}
		else if( item.beside )
			at = y - item.height;
		else
			y += item.height;
		item.offset = at + scroll - m.top;
		if( at >= m.top && at + item.drawnHeight <= m.bottom )
		{
			item.top = at;
			lastFoot = max( lastFoot, at + item.drawnHeight );
		}
	}
	// the phone's: a head never stands alone on the foot with its first row past it.  Only a page that
	// scrolls drops anything, and out.end is then the body's foot, so lastFoot needs no second look.
	if( m.headWithRow )
		for( Int i = 0; i < count; ++i )
		{
			if( items[ i ].kind != OPTIONS_FLOW_HEAD || items[ i ].top < 0 )
				continue;
			for( Int j = i + 1; j < count && items[ j ].kind != OPTIONS_FLOW_HEAD; ++j )
				if( items[ j ].shown )
				{
					if( items[ j ].top < 0 )
						items[ i ].top = -1;
					break;
				}
		}
	// the phone's: the drawn bands (a row, a head, the faders' one band) from the body's top to its foot,
	// the room left over shared between the gaps under the rows (a head keeps to its first row), so a page
	// that scrolls never shows a void over its cue
	if( m.spreadDrawn && scrolls )
	{
		Int used = 0, gaps = 0, lastTop = -1;
		Bool first = TRUE, afterHead = FALSE;
		for( Int i = 0; i < count; ++i )
		{
			if( items[ i ].top < 0 || items[ i ].top == lastTop )
				continue;
			if( !first && !afterHead )
				++gaps;
			first = FALSE;
			afterHead = items[ i ].kind == OPTIONS_FLOW_HEAD;
			used += items[ i ].drawnHeight;
			lastTop = items[ i ].top;
		}
		const Int spare = m.bottom - m.top - used;
		if( gaps > 0 && spare > 0 )
		{
			Int y = m.top, gap = 0, placed = m.top;
			lastTop = -1;
			first = TRUE;
			afterHead = FALSE;
			for( Int i = 0; i < count; ++i )
			{
				if( items[ i ].top < 0 )
					continue;
				if( items[ i ].top != lastTop )
				{
					if( !first && !afterHead )
						++gap;
					first = FALSE;
					afterHead = items[ i ].kind == OPTIONS_FLOW_HEAD;
					lastTop = items[ i ].top;
					placed = y + spare * gap / gaps;
					y += items[ i ].drawnHeight;
				}
				items[ i ].top = placed;
			}
		}
	}
	out.end = scrolls ? m.bottom : lastFoot;
	return out;
}

//-----------------------------------------------------------------------------
OptionsTreeFit optionsTreeFit( const Int counts[ OPTIONS_TREE_DEPTHS ], Int room, Int least, Int most )
{
	Int lines = 0;
	for( Int depth = 0; depth < OPTIONS_TREE_DEPTHS; ++depth )
		lines += counts[ depth ];

	OptionsTreeFit fit;
	fit.depth = OPTIONS_TREE_SETTINGS;
	while( fit.depth > OPTIONS_TREE_PAGES && lines * least > room )
		lines -= counts[ fit.depth-- ];
	fit.pitch = lines > 0 ? min( most, room / lines ) : most;
	return fit;
}

//-----------------------------------------------------------------------------
Int optionsTouchX( Int boardX, Real scale, Int screenWidth, Int insetLeft, Int insetRight )
{
	// the board's 0 on the screen held to either inset
	const Real fromLeft = (Real)insetLeft - OPTIONS_TOUCH_EDGE_LEFT * scale;
	const Real fromRight = (Real)( screenWidth - insetRight ) - OPTIONS_TOUCH_EDGE_RIGHT * scale;
	Real x;
	if( boardX <= OPTIONS_TOUCH_STRETCH_LEFT )
		x = fromLeft + boardX * scale;
	else if( boardX >= OPTIONS_TOUCH_STRETCH_RIGHT )
		x = fromRight + boardX * scale;
	else
	{
		const Real a = fromLeft + OPTIONS_TOUCH_STRETCH_LEFT * scale;
		const Real b = fromRight + OPTIONS_TOUCH_STRETCH_RIGHT * scale;
		x = a + ( b - a ) * (Real)( boardX - OPTIONS_TOUCH_STRETCH_LEFT ) / (Real)( OPTIONS_TOUCH_STRETCH_RIGHT - OPTIONS_TOUCH_STRETCH_LEFT );
	}
	return (Int)floorf( x + 0.5f );
}

//-----------------------------------------------------------------------------
Bool optionsSpreadSpans( Int *lefts, Int *rights, Int count, Int lo, Int hi, Int air )
{
	Int width = 0;
	for( Int i = 0; i < count; ++i )
		width += rights[ i ] - lefts[ i ];
	if( count <= 0 || width + air * ( count - 1 ) > hi - lo )
		return count <= 0;
	// left to right: none before lo, each at least air past the one before
	Int least = lo;
	for( Int i = 0; i < count; ++i )
	{
		const Int shift = least > lefts[ i ] ? least - lefts[ i ] : 0;
		lefts[ i ] += shift;
		rights[ i ] += shift;
		least = rights[ i ] + air;
	}
	// right to left: none past hi, each at least air before the one after; the room was checked, so the
	// first span is still at or past lo
	Int most = hi;
	for( Int i = count - 1; i >= 0; --i )
	{
		const Int shift = rights[ i ] > most ? rights[ i ] - most : 0;
		lefts[ i ] -= shift;
		rights[ i ] -= shift;
		most = lefts[ i ] - air;
	}
	return TRUE;
}

//-----------------------------------------------------------------------------
// What each row held before Options.ini reached it: GlobalData's constructor and GameData.ini, the
// values a first run plays with.  Taken once per GlobalData, because GameData blocks parse again later
// and by then a row holds the player's value.
static Int TheOptionDefaults[ sizeof( TheOptionCatalog ) / sizeof( TheOptionCatalog[ 0 ] ) ];
static const GlobalData *TheOptionDefaultsOwner = NULL;

Int optionDefaultValue( const OptionDef& def )
{
	return TheOptionDefaults[ &def - TheOptionCatalog ];
}

void loadOptionsFromPreferences( UserPreferences& pref )
{
	if( TheOptionDefaultsOwner != TheGlobalData )
	{
		TheOptionDefaultsOwner = TheGlobalData;
		for( Int i = 0; i < TheOptionCatalogCount; ++i )
			TheOptionDefaults[ i ] = TheOptionCatalog[ i ].get();
	}

	for( Int i = 0; i < TheOptionCatalogCount; ++i )
	{
		const OptionDef& def = TheOptionCatalog[ i ];

		UserPreferences::const_iterator it = pref.find( AsciiString( def.iniKey ) );
		if( it == pref.end() )
			continue;	// no key, so keep whatever GameData.ini's default put in GlobalData

		def.set( parseOptionValue( def, it->second ) );
	}

	// Foliage Quality took the place of four boxes on 2026-12-19: a file from before keeps the step its
	// boxes drew.  Ultra's lush layer is new, so all four ticked is High.
	if( pref.find( AsciiString( "FoliageQuality" ) ) == pref.end()
		&& pref.find( AsciiString( "GroundFoliage" ) ) != pref.end() )
	{
		static const char *const boxes[] = { "GroundFoliage", "EnhancedGrass", "LeafLightingMotion" };
		Int step = FOLIAGE_QUALITY_OFF;
		while( step < FOLIAGE_QUALITY_HIGH && pref.getBool( AsciiString( boxes[ step ] ), FALSE ) )
			++step;
		set_foliageQuality( step );
	}
}

//-----------------------------------------------------------------------------
void logOptionCatalog( void )
{
	AsciiString line;
	for( Int i = 0; i < TheOptionCatalogCount; ++i )
	{
		AsciiString entry;
		entry.format( " %s=%d", TheOptionCatalog[ i ].iniKey, TheOptionCatalog[ i ].get() );
		line.concat( entry );
	}
	DEBUG_LOG(( "OPTIONS%s\n", line.str() ));
}

//-----------------------------------------------------------------------------
void saveOptionsToPreferences( UserPreferences& pref )
{
	for( Int i = 0; i < TheOptionCatalogCount; ++i )
	{
		const OptionDef& def = TheOptionCatalog[ i ];
		pref[ AsciiString( def.iniKey ) ] = formatOptionValue( def, def.get() );
	}
}

//-----------------------------------------------------------------------------
// The phone's rows (OptionsCatalog.h).  forcedOff: held at 0 in memory, the row's off (Classic water and
// clouds, no glow, no multisampling, the Reforged bar across the whole screen).  The rest are the
// desktop's screen and mouse, hidden and left as they are: the platform layer owns the phone's window,
// and a desktop -touch run keeps its own.
struct PhoneOptionRow
{
	const char *iniKey;
	Bool forcedOff;
};

static const PhoneOptionRow ThePhoneOptionRows[] =
{
	// what a phone never draws
	{ "AmbientOcclusion", TRUE },
	{ "SunShafts", TRUE },
	{ "InternalHdr", TRUE },
	{ "Firelight", TRUE },
	{ "HeatHaze", TRUE },
	{ "SmokeFireLighting", TRUE },
	{ "VolumetricSmokeShadows", TRUE },
	{ "ShadowsForParticles", TRUE },
	{ "FoliageQuality", TRUE },
	{ "TerrainRelief", TRUE },
	{ "SnowCover", TRUE },
	{ "Weather", TRUE },
	{ "Atmosphere", TRUE },
	{ "MapLight", TRUE },
	{ "WaterStyle", TRUE },
	{ "CloudStyle", TRUE },
	{ "MSAA", TRUE },
	{ "FullDetailAtDistance", TRUE },
	{ "ParticleBounce", TRUE },
	{ "Bloom", TRUE },
	// Modern water's own rows: nothing reads them under Classic water
	{ "WaterReflection", FALSE },
	{ "WaterReflectionEnabled", FALSE },
	{ "WaterFftResolution", FALSE },
	{ "WaterRefractionQuality", FALSE },
	{ "WaterReflectionDetail", FALSE },
	{ "MapAwareWaveHeading", FALSE },
	{ "UnderwaterClarity", FALSE },
	// the desktop's: keyboard light, mouse, the window and the HUD the touch controls replace
	{ "ChromaLighting", TRUE },
	{ "EdgeScrollInWindowedMode", TRUE },
	{ "HudLayout", TRUE },
	{ "HudWidth", TRUE },
	{ "GridKeys", TRUE },
	{ "WheelZoomToCursor", FALSE },
	{ "WindowMode", FALSE },
	{ "FullscreenScaling", FALSE },
	{ "VSync", FALSE },
	{ "LowLatency", FALSE },
	{ "FrameGeneration", FALSE },
	{ "GraphicsApi", FALSE },
};

Bool optionHiddenOnPhone( const OptionDef& def )
{
	for( Int i = 0; i < (Int)( sizeof( ThePhoneOptionRows ) / sizeof( ThePhoneOptionRows[ 0 ] ) ); ++i )
		if( strcmp( def.iniKey, ThePhoneOptionRows[ i ].iniKey ) == 0 )
			return TRUE;
	return FALSE;
}

Int phoneMaxShadowQuality( void )
{
	return CpuClusters_isWeakPhone() ? (Int)WEAK_PHONE_MAX_SHADOW_QUALITY : (Int)PHONE_MAX_SHADOW_QUALITY;
}

Int phoneTextureFilteringEntryCount( void )
{
	return CpuClusters_isWeakPhone() ? (Int)WEAK_PHONE_TEXTURE_FILTERING_ENTRY_COUNT : (Int)PHONE_TEXTURE_FILTERING_ENTRY_COUNT;
}

Int phoneMaxParticleCount( void )
{
	return CpuClusters_isWeakPhone() ? (Int)WEAK_PHONE_MAX_PARTICLE_COUNT : (Int)PHONE_MAX_PARTICLE_COUNT;
}

void forcePhoneOptions( void )
{
	if( TheWritableGlobalData == NULL || !TheGlobalData->m_touchControls )
		return;

	for( Int i = 0; i < (Int)( sizeof( ThePhoneOptionRows ) / sizeof( ThePhoneOptionRows[ 0 ] ) ); ++i )
	{
		const OptionDef *def = ThePhoneOptionRows[ i ].forcedOff ? findOptionDef( ThePhoneOptionRows[ i ].iniKey ) : NULL;
		if( def && def->get() != 0 )
			def->set( 0 );
	}
	// the PC layout plays on the desktop's Reforged bar (HudLayout 0 above), the owner's pick of
	// 2026-12-14 over Classic: its powers stack beside the portrait instead of over it

	GlobalData *data = TheWritableGlobalData;
	// EA's heat shimmer is Heat Haze's other half on the screen; -rtShadows traces over any level
	data->m_useHeatEffects = FALSE;
	data->m_rtShadows = FALSE;
	data->m_shadowQuality = min( data->m_shadowQuality, phoneMaxShadowQuality() );
	// 0 is the card's own choice, which a recent one makes 16x
	if( data->m_anisotropyLevel <= 0 || data->m_anisotropyLevel > PHONE_MAX_ANISOTROPY )
		data->m_anisotropyLevel = PHONE_MAX_ANISOTROPY;
	if( phoneTextureFilteringEntryCount() <= TEXTURE_FILTER_ANISOTROPIC )
		data->m_textureFilterMode = min( data->m_textureFilterMode, (Int)TEXTURE_FILTER_ANISOTROPIC - 1 );
	if( data->m_frameRateLimit != FRAME_RATE_LIMIT_30 )
		data->m_frameRateLimit = FRAME_RATE_LIMIT_60;
	data->m_maxParticleCount = min( data->m_maxParticleCount, phoneMaxParticleCount() );
	if( data->m_particleCapOverride > phoneMaxParticleCount() )
		data->m_particleCapOverride = phoneMaxParticleCount();
	data->m_gpuParticleCapacity = min( data->m_gpuParticleCapacity, (Int)PHONE_GPU_PARTICLE_CAPACITY );
	if( data->m_gpuParticleCapacityOverride > PHONE_GPU_PARTICLE_CAPACITY )
		data->m_gpuParticleCapacityOverride = PHONE_GPU_PARTICLE_CAPACITY;
}

Int phoneGraphicsQualityValue( const GraphicsQualityRow &row, Int value )
{
	if( strcmp( row.control, "ParticleCapSlider" ) == 0 )
		return min( value, phoneMaxParticleCount() );
	if( strcmp( row.control, "ComboBoxShadowQuality" ) == 0 )
		return min( value, phoneMaxShadowQuality() );
	if( strcmp( row.control, "ComboBoxTextureFilter" ) == 0 && phoneTextureFilteringEntryCount() <= TEXTURE_FILTER_ANISOTROPIC )
		return min( value, (Int)TEXTURE_FILTER_ANISOTROPIC - 1 );
	if( strcmp( row.control, "SliderAnisotropy" ) == 0 && ( value <= 0 || value > PHONE_MAX_ANISOTROPY ) )
		return PHONE_MAX_ANISOTROPY;
	// forcePhoneOptions holds EA's shimmer off, so a preset's column with it on matched no phone's boxes
	if( strcmp( row.control, "CheckHeatEffects" ) == 0 )
		return 0;
	return value;
}

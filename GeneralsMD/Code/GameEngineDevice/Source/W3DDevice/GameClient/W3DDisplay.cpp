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

// FILE: W3DDisplay.cpp ///////////////////////////////////////////////////////
//
// W3D Implementation for the Game Display which is responsible for creating
// and maintaning the entire visual display
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////

static void drawFramerateBar(void);

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include "Platform/RenderEffects.h"
#include "Platform/RenderParticles.h"
#include "Platform/RenderPost.h"
#include <stdlib.h>
#include <algorithm>
#include "Lib/ArabicText.h"
#include "Lib/Clock.h"
#if defined(_WIN32)
#include <windows.h>
#include <condition_variable>
#include <mutex>
#endif
#if defined(_WIN32)
#include <io.h>
#endif
#include <time.h>
#include "stringex.h"

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "Common/ThingFactory.h"
#include "Common/LogicThread.h"
#include "Common/GameEngine.h"
#include "GameClient/LookAtXlat.h"
#include "Common/GlobalData.h"
#include "Common/Monitors.h"
#include "Common/OptionsCatalog.h"
#include "dx8wrapper.h"
#include "ffprobe.h"
#include "ffshadercache.h"
#include "dx11runtime.h"
#include "W3DDevice/GameClient/W3DCinematicCamera.h"
#include "Common/Recorder.h"
#include "Common/PerfTimer.h"
#include "Common/JobSystem.h"
#include "Common/FileSystem.h"
#include "Common/LocalFileSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/UserPreferences.h"
#include "Common/GameLOD.h"
#include "Common/DrawModule.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/PhysicsUpdate.h"

#include "GameClient/CommandXlat.h"	// FilterTypes, for the render scale's screen filters
#include "GameClient/Drawable.h"
#include "W3DDevice/GameClient/W3DSmoothMotion.h"
#include "W3DDevice/GameClient/Module/W3DFractureDraw.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/Module/W3DTracerDraw.h"
#include "GameLogic/Object.h"
#include "GameClient/Keyboard.h"		// TheKeyboard; on Windows WinMain.h brought it too
#include "Platform/SleepMilliseconds.h"
#include "GameClient/GameText.h"
#include "GameClient/GameConsole.h"
#include "GameClient/GraphDraw.h"
#include "GameClient/LoadScreen.h"
#include "GameClient/Line2D.h"
#include "GameClient/Mouse.h"
#include "GameClient/Shell.h"
#include "GameClient/ObserverCamera.h"
#include "GameClient/CinemaDirector.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/Water.h"

#include "GameNetwork/NetworkInterface.h"
#include "Common/ModelState.h"
#include "Lib/BaseType.h"
#include "W3DDevice/Common/W3DConvert.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DGameClient.h"
#include "W3DDevice/GameClient/W3DFileSystem.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "W3DDevice/GameClient/W3DParticleSys.h"
#include "W3DDevice/GameClient/W3DView.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "W3DDevice/GameClient/W3DVideobuffer.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DDebugDisplay.h"
#include "W3DDevice/GameClient/W3DDisplayString.h"
#include "W3DDevice/GameClient/W3DProjectedShadow.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WWMath/wwmath.h"
#if defined(_WIN32)
#include "WWLib/registry.h"
#endif
#include "WW3D2/ww3d.h"
#include "WW3D2/predlod.h"
#include "WW3D2/part_emt.h"
#include "WW3D2/part_ldr.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/ww3dformat.h"
#include "WW3D2/agg_def.h"
#include "WW3D2/render2dsentence.h"
#include "W3DDevice/GameClient/TextRing.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/textureloader.h"
#include "WW3D2/colorspace.h"
#if defined(_WIN32)
#include "WW3D2/dx8webbrowser.h"
#endif
#include "WW3D2/mesh.h"
#include "WW3D2/hlod.h"
#include "WW3D2/meshmatdesc.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/rddesc.h"
#include "TARGA.H"
#include "Lib/BaseType.h"

#include "GameLogic/ScriptEngine.h"		// For TheScriptEngine - jkmcd
#include "GameLogic/GameLogic.h"
#include "GameLogic/PartitionManager.h"	// isCellAlwaysShrouded, the Apocalypse fog ring's thin shroud
#include "GameLogic/ApocalypseDirector.h"	// isWarnedCell, the gates the next wave gathers at

#if defined(_WIN32)
#include "WinMain.h"
#else
// The window the device draws into: C2's, and null under -headless.  On Windows, WinMain's HWND, which
// RenderWindow is there.
extern RenderWindow ApplicationHWnd;
// What applyWindowFrame and sizeWindowToClient do to the window on Windows, the window's owner does here.
#include "W3DDevice/GameClient/W3DWindowHooks.h"
W3DWindowFrameHook TheW3DWindowFrameHook = NULL;
W3DWindowSizeHook TheW3DWindowSizeHook = NULL;
#endif
#include "zhio.h"		// zh_fopen, zh_remove, zh_mkdir: the engine's Windows-spelled paths (C1)

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

// DEFINE AND ENUMS ///////////////////////////////////////////////////////////
#define W3D_DISPLAY_DEFAULT_BIT_DEPTH 32

#define no_SAMPLE_DYNAMIC_LIGHT	1
#ifdef SAMPLE_DYNAMIC_LIGHT
static W3DDynamicLight * theDynamicLight = NULL;
static Real theLightXOffset = 0.1f;
static Real theLightYOffset = 0.07f;
static Int theFlashCount = 0;
#endif

//*****************************************************************************************
//*****************************************************************************************
//**** Start Statistical Dump *************************************************************
//*****************************************************************************************

#ifdef DUMP_PERF_STATS

#include <cstdarg>

class StatDumpClass
{
public:
	StatDumpClass( const char *fname );
	~StatDumpClass();
	void dumpStats( Bool brief = FALSE, Bool flagSpikes = FALSE );

protected:
	FILE *m_fp;
};

//=============================================================================
//Open the file once at the beginning of the game -- everything appends to it.
//=============================================================================
StatDumpClass::StatDumpClass( const char *fname )
{
	char buffer[ _MAX_PATH ];
	GetModuleFileName( NULL, buffer, sizeof( buffer ) );
	char *pEnd = buffer + strlen( buffer );
	while( pEnd != buffer )
	{
		if( *pEnd == '\\' )
		{
			*pEnd = 0;
			break;
		}
		pEnd--;
	}
	AsciiString fullPath;
	fullPath.format( "%s\\%s", buffer, fname );
	m_fp = fopen( fullPath.str(), "wt" );
}

//=============================================================================
//Close the file at the end of the application 
//=============================================================================
StatDumpClass::~StatDumpClass()
{
	if( m_fp )
	{
		fclose( m_fp );
	}
}

static const char *getCurrentTimeString(void)
{
	time_t aclock;
	time(&aclock);
	struct tm *newtime = localtime(&aclock);
	return asctime(newtime);
}

//=============================================================================
//Dump the stats
//=============================================================================


static Bool s_notFirstDump = FALSE;

void StatDumpClass::dumpStats( Bool brief, Bool flagSpikes )
{
	if( !m_fp )
	{
		return;
	}

  
  Bool beBrief = brief & s_notFirstDump;
  s_notFirstDump = TRUE;

	fprintf( m_fp, "----------------------------------------------------------------\n" );
	fprintf( m_fp, "Performance Statistical Dump -- Frame %d\n", TheGameLogic->getFrame() );
  if ( ! beBrief )
  {
	  //static char buf[1024];
	  fprintf( m_fp, "Time:\t%s", getCurrentTimeString() );
	  fprintf( m_fp, "Map:\t%s\n", TheGlobalData->m_mapName.str());
	  fprintf( m_fp, "Side:\t%s\n", ThePlayerList->getLocalPlayer()->getSide().str());
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
  }

	//FPS
	Real fps = TheDisplay->getAverageFPS();
	fprintf( m_fp, "Average FPS: %.1f (%.5f msec)\n", fps, 1000.0f / fps );
  if ( flagSpikes && fps<20.0f )
  	fprintf( m_fp, "                                                                      FPS OUT OF TOLERANCE\n" );


	//Rendering stats
	fprintf( m_fp, "Draws: %d \nSkins: %d \nSortedPolys: %d \nSkinPolys: %d\n",(Int)Debug_Statistics::Get_Draw_Calls(),
		(Int)Debug_Statistics::Get_DX8_Skin_Renders(),
		(Int)Debug_Statistics::Get_Sorting_Polygons(), (Int)Debug_Statistics::Get_DX8_Skin_Polygons());

	Int onScreenParticleCount = TheParticleSystemManager->getOnScreenParticleCount();

  if ( flagSpikes )
  {
    if ( Debug_Statistics::Get_Draw_Calls()>2000 )
  	  fprintf( m_fp, "                                                                      DRAWS OUT OF TOLERANCE(2000)\n" );
    if ( Debug_Statistics::Get_Sorting_Polygons() > (onScreenParticleCount*2) + 300 )
  	  fprintf( m_fp, "                                                                      NON-PARTICLE-SORTS OUT OF TOLERANCE(300)\n" );
    if ( Debug_Statistics::Get_DX8_Skin_Renders()>100 )
  	  fprintf( m_fp, "                                                                      SKINS OUT OF TOLERANCE(100)\n" );
  }


	//Object stats
	UnsignedInt objCount = TheGameLogic->getObjectCount();
	UnsignedInt objScreenCount = TheGameClient->getRenderedObjectCount();
	fprintf( m_fp, "Objects: %d in world (%d onscreen)\n", objCount, objScreenCount );
  if ( flagSpikes && objCount > 800 )
  	fprintf( m_fp, "                                                                      OBJS OUT OF TOLERANCE(800)\n" );

	//AI stats
	UnsignedInt numAI, numMoving, numAttacking, numWaitingForPath, overallFailedPathfinds;
	TheGameLogic->getAIMetricsStatistics( &numAI, &numMoving, &numAttacking, &numWaitingForPath, &overallFailedPathfinds );
	fprintf( m_fp, "\n" );
	fprintf( m_fp, "AI Statistics:\n" );
	fprintf( m_fp, "  Total AI Objects: %d\n", numAI );
	fprintf( m_fp, "    -moving: %d\n", numMoving );
	fprintf( m_fp, "    -attacking: %d\n", numAttacking );
	fprintf( m_fp, "    -waiting for path: %d\n", numWaitingForPath );
	fprintf( m_fp, "  Total failed pathfinds: %d\n", overallFailedPathfinds );
  if ( flagSpikes && overallFailedPathfinds > 0 )
  	fprintf( m_fp, "                                                                      FAILEDPATHFINDS OUT OF TOLERANCE(0)\n" );
	fprintf( m_fp, "\n" );

	// Script stats
	Real timeLastFrame, slowScript1, slowScript2;
	AsciiString slowScripts = TheScriptEngine->getStats(&timeLastFrame, &slowScript1, &slowScript2);
	fprintf( m_fp, "\n" );
	fprintf( m_fp, "Script Engine Statistics:\n" );
	fprintf( m_fp, "  Total time last frame: %.5f msec\n", timeLastFrame*1000 );
	fprintf( m_fp, "    -Slowest 2 scripts      %s\n", slowScripts.str() );
	fprintf( m_fp, "    -Slowest 2 script times %.5f msec, %.5f msec \n", slowScript1*1000, slowScript2*1000 );
  if ( flagSpikes && slowScript1*1000 > 0.2f || slowScript2*1000 > 0.2f )
  	fprintf( m_fp, "                                                                      SLOW SCRIPT OUT OF TOLERANCE(0.2)\n" );
	fprintf( m_fp, "\n" );



	//PartitionMgr stats
	double gcoTimeThisFrameTotal, gcoTimeThisFrameAvg;
	ThePartitionManager->getPMStats(gcoTimeThisFrameTotal, gcoTimeThisFrameAvg);
	fprintf(m_fp, "Partition Manager Statistics:\n");
	fprintf(m_fp, "  Total time for object scans this frame is %.5f msec\n", gcoTimeThisFrameTotal);
	fprintf(m_fp, "  Avg time per object scan this frame is %.5f msec\n", gcoTimeThisFrameAvg);
	fprintf( m_fp, "\n" );

	// setup texture stats
	Debug_Statistics::Record_Texture_Mode(Debug_Statistics::RECORD_TEXTURE_SIMPLE/*RECORD_TEXTURE_NONE*/);

	fprintf( m_fp, "Video Statistics:\n" );
	//Particle system stats
	fprintf( m_fp, "  Particle Systems: %d\n", TheParticleSystemManager->getParticleSystemCount() );
	Int totalParticles = TheParticleSystemManager->getParticleCount();
	fprintf( m_fp, "  Particles: %d in world (%d onscreen)\n", totalParticles, onScreenParticleCount );

  if ( flagSpikes && totalParticles > TheGlobalData->m_maxParticleCount - 10 )
  	fprintf( m_fp, "                                                                      PARTICLES OUT OF TOLERANCE(CAP-10)\n" );
  if ( flagSpikes && onScreenParticleCount > TheGlobalData->m_maxParticleCount - 10 )
  	fprintf( m_fp, "                                                                      ON_SCREEN_PARTICLES OUT OF TOLERANCE(CAP-10)\n" );


	// polygons this frame	
	Int polyPerFrame = Debug_Statistics::Get_DX8_Polygons();
	Int polyPerSecond = (Int)(polyPerFrame * fps);
	fprintf( m_fp, "  Polygons: %d per frame (%d per second)\n", polyPerFrame, polyPerSecond );

	// vertices this frame
	fprintf( m_fp, "  Vertices: %d\n", Debug_Statistics::Get_DX8_Vertices() );

	//
	// I'm adjusting the texture memory usage counter by subtracting 
	// out the terrain alpha texture (since it's really == terrain texture).
	//
	fprintf( m_fp, "  Video RAM: %d\n", Debug_Statistics::Get_Record_Texture_Size() - 1376256 );

	// terrain stats
	fprintf( m_fp, "  3-Way Blends: %d/%d, \n Shoreline Blends: %d/%d\n", TheTerrainRenderObject->getNumExtraBlendTiles(TRUE),TheTerrainRenderObject->getNumExtraBlendTiles(FALSE), TheTerrainRenderObject->getNumShoreLineTiles(TRUE),TheTerrainRenderObject->getNumShoreLineTiles(FALSE));
  if ( flagSpikes && TheTerrainRenderObject->getNumExtraBlendTiles(TRUE) > 2000 )
  	fprintf( m_fp, "                                                                      3-WAYS OUT OF TOLERANCE(2000)\n" );
  if ( flagSpikes && TheTerrainRenderObject->getNumShoreLineTiles(TRUE) > 2000 )
  	fprintf( m_fp, "                                                                      SHORELINES OUT OF TOLERANCE(2000)\n" );

	fprintf( m_fp, "\n" );

#if defined(_DEBUG) || defined(_INTERNAL)
  if ( ! beBrief )
  {
    TheAudio->audioDebugDisplay( NULL, NULL, m_fp );
	  fprintf( m_fp, "\n" );
  }
#endif
	
#ifdef MEMORYPOOL_DEBUG
	//Report memory usage.
	TheMemoryPoolFactory->debugMemoryReport( REPORT_FACTORYINFO | REPORT_POOLINFO, 0, 0, m_fp );
#else
	fprintf( m_fp, "Memory Report -- unavailable \n(build doesn't have MEMORYPOOL_DEBUG defined)\n" );
#endif
	fprintf( m_fp, "\n" );

	fprintf( m_fp, "%s", TheSubsystemList->dumpTimesForAll().str());

  if ( ! beBrief )
  {
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
	  fprintf( m_fp, "END -- Frame %d\n", TheGameLogic->getFrame() );
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
  }
	fprintf( m_fp, "\n\n" );
	fflush(m_fp);
}

StatDumpClass TheStatDump("StatisticsDump.txt");

#endif //DUMP_PERF_STATS

//*****************************************************************************************
//**** End Statistical Dump ***************************************************************
//*****************************************************************************************
//*****************************************************************************************



///////////////////////////////////////////////////////////////////////////////
// DEFINITIONS ////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

//=============================================================================
RTS3DScene *W3DDisplay::m_3DScene = NULL;
RTS2DScene *W3DDisplay::m_2DScene = NULL;
RTS3DInterfaceScene *W3DDisplay::m_3DInterfaceScene = NULL;
W3DAssetManager *W3DDisplay::m_assetManager = NULL;

//=============================================================================
	// note, can't use the ones from PerfTimer.h 'cuz they are currently
	// only valid when "-vtune" is used... (srj)
inline Int64 getPerformanceCounter()
{
	Int64 tmp;
	tmp = Clock_Ticks();
	return tmp;
}

inline Int64 getPerformanceCounterFrequency()
{
	Int64 tmp;
	tmp = Clock_Ticks_Per_Second();
	return tmp;
}

// W3DDisplay::W3DDisplay =====================================================
/** */
//=============================================================================
W3DDisplay::W3DDisplay()
{
	Int i;

	m_initialized = false;
	m_assetManager = NULL;
	m_3DScene = NULL;
	m_2DScene = NULL;
	m_3DInterfaceScene = NULL;
	m_averageFPS = TheGlobalData->m_framesPerSecondLimit;
#if defined(_DEBUG) || defined(_INTERNAL)
	m_timerAtCumuFPSStart = 0;
#endif
	for (i=0; i<LightEnvironmentClass::MAX_LIGHTS; i++)
		m_myLight[i] = NULL;
	m_2DRender = NULL;
	m_batch2D = FALSE;
	m_batch2DOpen = FALSE;
	m_batch2DKeepOpen = FALSE;
	m_batch2DImage = NULL;
	m_isClippedEnabled = FALSE;
	m_clipRegion.lo.x = 0;
	m_clipRegion.lo.y = 0;
	m_clipRegion.hi.x = 0;
	m_clipRegion.hi.y = 0;

	for (i = 0; i < DisplayStringCount; i++)
		m_displayStrings[i] = NULL;

}  // end W3DDisplay

static void finishVideo(void);

// W3DDisplay::~W3DDisplay ====================================================
/** */
//=============================================================================
// R1's aircraft-lead measurement (smoothMotionApply, below), reported by the destructor.
static double s_aircraftLeadSum = 0.0;
static unsigned long long s_aircraftLeadCount = 0;
static Real s_aircraftLeadMax = 0.0f;
static Real s_aircraftRadiusMax = 0.0f;
static Int64 s_smoothPassTicks = 0;			// R1's captures, blend and restore, together, over the run
static unsigned long long s_smoothPasses = 0;
// R1's pacing (notePacing, below): the spread of the picture's game time about the wall clock, [0] a
// tick's state held until the next, [1] blended
static double s_pacingSpread[2] = { 0.0, 0.0 };
static unsigned long long s_pacingPictures = 0;

W3DDisplay::~W3DDisplay()
{
	freeModelPreviews();
	closeShowcase();
	closeUnitStage();
	freeTintedImages();
	W3DParticleSystemManager::releaseCloudResources();
	W3DParticleSystemManager::releaseGpuResources();
	// R1: how each captured model was treated per tick, for the snap rules' tuning.
	{
		const unsigned long long *counts = SmoothMotion_Counts();
		unsigned long long total = 0;
		for (Int i = 0; i < SMOOTH_SNAP_COUNT; ++i)
			total += counts[i];
		if (total > 0 && getenv("ZH_SMOOTH_MOTION_STATS") != NULL)
		{
			fprintf(stderr, "smooth motion: %llu model ticks:", total);
			for (Int i = 0; i < SMOOTH_SNAP_COUNT; ++i)
				fprintf(stderr, " %s %llu;", SmoothMotion_SnapName((SmoothMotionSnap)i), counts[i]);
			fprintf(stderr, "\n");
		}
		if (s_smoothPasses > 0 && getenv("ZH_SMOOTH_MOTION_STATS") != NULL)
			fprintf(stderr, "smooth motion: capture, blend and restore cost %.1f us a render frame over %llu frames\n",
				(double)s_smoothPassTicks * 1.0e6 / (double)Clock_Ticks_Per_Second() / (double)s_smoothPasses, s_smoothPasses);
		if (s_pacingPictures > 0 && getenv("ZH_SMOOTH_MOTION_STATS") != NULL)
			fprintf(stderr, "smooth motion: pacing over %llu pictures, shown game time about the wall clock spreads %.2f ms stepped, %.2f ms blended\n",
				s_pacingPictures, sqrt(s_pacingSpread[0] / (double)s_pacingPictures), sqrt(s_pacingSpread[1] / (double)s_pacingPictures));
		if (s_aircraftLeadCount > 0 && getenv("ZH_SMOOTH_MOTION_STATS") != NULL)
			fprintf(stderr, "smooth motion: aircraft lead (logic position ahead of the drawn one): %llu samples, mean %.2f, max %.2f world units; the largest aircraft's bounding radius %.2f\n",
				s_aircraftLeadCount, s_aircraftLeadSum / (double)s_aircraftLeadCount, s_aircraftLeadMax, s_aircraftRadiusMax);
	}

	// a -video run that ended before its range did, on -maxframes or a decided match, still gets its movie
	finishVideo();

	// What -ffshader did, written from here because WW3D2 is built without RELEASE_DEBUG_LOGGING
	// and its own WWDEBUG_SAY does not exist in a shipping build.  Before W3D shuts down, which is
	// where the cache is released.
	if( CombinerShaders_Are_Enabled() )
	{
		unsigned compiled = 0;
		unsigned refusedDescriptions = 0;
		unsigned long long shadedDraws = 0;
		unsigned long long refusedDraws = 0;
		CombinerShaderCache_Statistics( compiled, refusedDescriptions, shadedDraws, refusedDraws );
		DEBUG_LOG(("-ffshader: %u programs compiled, %u descriptions refused; %I64u draws shaded, "
			"%I64u left on the fixed-function path\n",
			compiled, refusedDescriptions, shadedDraws, refusedDraws));
	}

	// a 2D batch that went past one draw's room and was split, on either device (WW3D2 cannot log it)
	{
		int splitVertices, splitIndices;
		if( Render2DClass::Get_First_Split( splitVertices, splitIndices ) )
			DEBUG_LOG(("Render2D: batch split at %d vertices %d indices\n", splitVertices, splitIndices));
	}

	// Same reason as above: WW3D2 has no logging in a shipping build, and a -dx11 run that made no
	// device at all would otherwise look exactly like one that made a device nothing drew through.
	if( Direct3D11_Is_Enabled() )
	{
		unsigned pipelines = 0;
		unsigned long long drawsMade = 0;
		unsigned long long drawsRefused = 0;
		unsigned twinBuffers = 0;
		unsigned long long twinBytes = 0;
		unsigned texturesMirrored = 0;
		unsigned texturesReused = 0;
		unsigned texturesRefused = 0;
		Direct3D11_Statistics( pipelines, drawsMade, drawsRefused );
		Direct3D11_Twin_Statistics( twinBuffers, twinBytes );
		Direct3D11_Texture_Statistics( texturesMirrored, texturesReused, texturesRefused );
		DEBUG_LOG(("-dx11: device %s; %u buffers mirrored (%I64u KB); %u textures mirrored, "
			"%u reused, %u refused; %u pipelines built, %I64u draws made, %I64u refused\n",
			Direct3D11_Is_Active() ? "created" : "REFUSED",
			twinBuffers, twinBytes / 1024,
			texturesMirrored, texturesReused, texturesRefused,
			pipelines, drawsMade, drawsRefused));
		if( Direct3D11_Is_Active() )
		{
			DEBUG_LOG(("-dx11 constants: %s\n", Direct3D11_Constant_Path()));
			DEBUG_LOG(("-dx11 water: %s\n", Direct3D11_Water_Report().c_str()));
		}
		unsigned programsShipped = 0;
		unsigned programsHeld = 0;
		unsigned programsOffFrame = 0;
		double longestOffFrame = 0.0;
		unsigned long long drawsWaited = 0;
		Direct3D11_Program_Statistics( programsShipped, programsHeld, programsOffFrame, longestOffFrame,
			drawsWaited );
		DEBUG_LOG(("-dx11 programs: %u shipped with the game, %u held at the end; %u compiled off the "
			"frame (longest %.0f ms), %I64u draws left out while they compiled\n",
			programsShipped, programsHeld, programsOffFrame, longestOffFrame, drawsWaited));
		unsigned long long instancedDraws = 0;
		unsigned long long instancesDrawn = 0;
		Direct3D11_Instancing_Statistics( instancedDraws, instancesDrawn );
		DEBUG_LOG(("-dx11 instancing: %I64u draws drew %I64u meshes\n", instancedDraws, instancesDrawn));

		unsigned long long noBuffer = 0;
		unsigned long long noStage = 0;
		unsigned long long noLayout = 0;
		unsigned long long noProgram = 0;
		unsigned long long noObject = 0;
		unsigned long long foreignShader = 0;
		unsigned long long noTexture = 0;
		Direct3D11_Refusals( noBuffer, noStage, noLayout, noProgram, noObject, foreignShader,
			noTexture );
		DEBUG_LOG(("-dx11 refusals: %I64u no buffer, %I64u no texture stage, %I64u no input layout, "
			"%I64u no program, %I64u no device object, %I64u engine shader bound, "
			"%I64u unmirrored texture\n",
			noBuffer, noStage, noLayout, noProgram, noObject, foreignShader, noTexture));

		// The distinct states behind those counts.  There are a few dozen at most - the engine sets
		// the same handful over and over - and each one names what is missing from the picture.
		const unsigned refusedCount = Direct3D11_Refused_Description_Count();
		for( unsigned refused = 0; refused < refusedCount; refused++ )
			DEBUG_LOG(("-dx11 refused: %s\n", Direct3D11_Refused_Description( refused )));

		if( Direct3D11_Texture_First_Refusal()[0] != '\0' )
			DEBUG_LOG(("-dx11 texture: %s\n", Direct3D11_Texture_First_Refusal()));

		const unsigned shapeCount = Direct3D11_Texture_Copy_Shape_Count();
		for( unsigned shape = 0; shape < shapeCount; shape++ )
			DEBUG_LOG(("-dx11 copies: %s\n", Direct3D11_Texture_Copy_Shape( shape )));

		// The text textures lead that list, and these are the strings they were built for.
		W3DDisplayString_logSentenceBuilds();

		unsigned long long targetsBound = 0;
		unsigned long long targetsRestored = 0;
		unsigned long long drawsIntoTargets = 0;
		Direct3D11_Target_Statistics( targetsBound, targetsRestored, drawsIntoTargets );
		DEBUG_LOG(("-dx11 targets: %I64u binds, %I64u restores, %I64u draws landed in a texture\n",
			targetsBound, targetsRestored, drawsIntoTargets));

		if( Direct3D11_Diagnostic()[0] != '\0' )
			DEBUG_LOG(("-dx11 note: %s\n", Direct3D11_Diagnostic()));

		DEBUG_LOG(("-dx11 post: %s\n", Direct3D11_Post_Diagnostic()));

		const unsigned traceCount = Direct3D11_Target_Trace_Count();
		for( unsigned trace = 0; trace < traceCount; trace++ )
			DEBUG_LOG(("-dx11 target trace: %s\n", Direct3D11_Target_Trace( trace )));

		const unsigned pipelineCount = Direct3D11_Pipeline_Report_Count();
		for( unsigned pipeline = 0; pipeline < pipelineCount; pipeline++ )
			DEBUG_LOG(("-dx11 drew: %s\n", Direct3D11_Pipeline_Report( pipeline )));

		const unsigned foreignCount = Direct3D11_Foreign_Report_Count();
		for( unsigned foreign = 0; foreign < foreignCount; foreign++ )
			DEBUG_LOG(("-dx11 foreign: %s\n", Direct3D11_Foreign_Report( foreign )));

		const unsigned noteCount = Direct3D11_Texture_Note_Count();
		for( unsigned note = 0; note < noteCount; note++ )
			DEBUG_LOG(("-dx11 16bit: %s\n", Direct3D11_Texture_Note( note )));

		if( Direct3D11_First_Compiler_Error()[0] != '\0' )
			DEBUG_LOG(("-dx11 compiler: %s\n", Direct3D11_First_Compiler_Error()));
	}

	// get rid of the debug display
	delete m_debugDisplay;

	// delete the display strings
	for (int i = 0; i < DisplayStringCount; i++)
		TheDisplayStringManager->freeDisplayString(m_displayStrings[i]);

	// delete 2D renderer
	if( m_2DRender )
	{

		m_2DRender->Reset();
		delete m_2DRender;
		m_2DRender = NULL;

	}  // end if

	//
	// delete all our views now since they are W3D views and we need to
	// free them BEFORE we shutdown W3D
	//
	Display::deleteViews();

	REF_PTR_RELEASE( m_3DScene );
	REF_PTR_RELEASE( m_2DScene );
	REF_PTR_RELEASE( m_3DInterfaceScene );
	for (Int j=0; j<LightEnvironmentClass::MAX_LIGHTS; j++)
		REF_PTR_RELEASE( m_myLight[j] );

	PredictiveLODOptimizerClass::Free();

	// shutdown
	Debug_Statistics::Shutdown_Statistics();
	// the shader manager and the browser control are the two things init skipped under -nodevice,
	// so they are the two things there is nothing here to take down
	const Bool hadDevice = !(TheGlobalData && TheGlobalData->m_noRenderDevice);
	if( hadDevice )
		W3DShaderManager::shutdown();
	m_assetManager->Free_Assets();
	delete m_assetManager;
	WW3D::Shutdown();
	WWMath::Shutdown();
#if defined(_WIN32)	// the embedded browser: Windows only
	if( hadDevice )
		DX8WebBrowser::Shutdown();
#endif
	delete TheW3DFileSystem;
	TheW3DFileSystem = NULL;

}  // end ~W3DDisplay


Bool IS_FOUR_BY_THREE_ASPECT( Real x, Real y )
{
  if ( y == 0 )
    return FALSE;
  
  Real aspectRatio = fabs( x / y ); 
  return (( aspectRatio > 1.332f) && ( aspectRatio < 1.334f));
  
}


void W3DDisplay::setGamma(Real gamma, Real bright, Real contrast, Bool calibrate)
{
	if (m_windowed)
		return;	//we don't allow gamma to change in window because it would affect desktop.

	DX8Wrapper::Set_Gamma(gamma,bright,contrast,calibrate, false);
}

/*Giant hack in order to keep the game from getting stuck when alt-tabbing*/
void Reset_D3D_Device(bool active)
{
	if (TheDisplay && WW3D::Is_Initted() && !TheDisplay->getWindowed())
	{
		W3DParticleSystemManager::releaseCloudResources();
		// On Windows nothing owns the display exclusively under either renderer, so leaving loses no
		// device: the window covering the monitor goes, and comes back with the game.
#if defined(_WIN32)
		DX8Wrapper::Apply_Fullscreen_Display(active);
		return;
#endif
		if (active)
		{	
			//switch back to desired mode when user alt-tabs back into game
			WW3D::Set_Render_Device( WW3D::Get_Render_Device(),TheDisplay->getWidth(),TheDisplay->getHeight(),TheDisplay->getBitDepth(),TheDisplay->getWindowed(),true, true);
#if defined(_WIN32)	// Windows 9x's alt-tab; there is no counterpart anywhere else
			OSVERSIONINFO	osvi;
			osvi.dwOSVersionInfoSize=sizeof(OSVERSIONINFO);
			if (GetVersionEx(&osvi))
			{	//check if we're running Win9x variant since they have buggy alt-tab that requires
				//reloading all textures.
				if (osvi.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS)
				{	//only do this on Win9x boxes because it makes alt-tab very slow.
						WW3D::_Invalidate_Textures();
				}
			}
#endif
		}
		else
		{
			//switch to windowed mode whenever the user alt-tabs out of game. Don't restore assets after reset since we'll do it when returning.
			WW3D::Set_Render_Device( WW3D::Get_Render_Device(),TheDisplay->getWidth(),TheDisplay->getHeight(),TheDisplay->getBitDepth(),TheDisplay->getWindowed(),true, true, false);
		}
	}
}

//=============================================================================
/** The monitor Options.ini names, or the primary. */
//=============================================================================
static MonitorEntry chosenMonitor( void )
{
	return findMonitor( TheGlobalData ? TheGlobalData->m_monitor.str() : "" );
}

//=============================================================================
/** Dress the application window for one WindowModeType, while the game is running.
	*
	* WinMain picks this style once, before the engine exists, out of the command line and
	* Options.ini - which is why changing the setting in the options screen only ever showed up on
	* the next run.  The rules are WinMain's own (initializeAppWindows): a frame and a caption for a
	* plain window, neither for the two that own the screen, and a system menu on all of them so
	* alt+F4 still closes it.
	*
	* ApplicationIsBorderless has to travel with it: WndProc reads it on every WM_SIZE to keep a
	* borderless window pinned at the origin. */
//=============================================================================
static void applyWindowFrame( Int mode )
{
#if defined(_WIN32)
	extern RenderWindow ApplicationHWnd;	// WinMain's HWND on Windows
	extern Bool ApplicationIsBorderless;

	// a headless run has no picture at all, so there is nothing for any of the three to mean
	if( ApplicationHWnd == NULL || ( TheGlobalData && TheGlobalData->m_headless ) )
		return;

	ApplicationIsBorderless = ( mode == WINDOW_MODE_BORDERLESS );

	UnsignedInt style = WS_POPUP | WS_VISIBLE | WS_SYSMENU;
	if( mode == WINDOW_MODE_WINDOWED )
		style |= WS_DLGFRAME | WS_CAPTION | WS_MINIMIZEBOX;		// see WinMain: windowed means a real window

	::SetWindowLong( ApplicationHWnd, GWL_STYLE, style );

	//
	// The resize that follows keeps the top left corner where it is (SWP_NOMOVE), so a window that
	// is about to cover the display is put at the monitor's corner now - otherwise it hangs off the
	// bottom right by however far down the screen it happened to be sitting.
	//
	const RenderRect screen = chosenMonitor().rect;
	const UINT move =( mode == WINDOW_MODE_WINDOWED ) ? SWP_NOMOVE : 0;
	::SetWindowPos( ApplicationHWnd,
									( mode == WINDOW_MODE_WINDOWED ) ? HWND_TOP : HWND_TOPMOST,
									screen.left, screen.top, 0, 0, SWP_NOSIZE | SWP_FRAMECHANGED | move );
#else
	// the window is C2's off Windows: the same rules, and the platform layer's hook does the dressing
	extern RenderWindow ApplicationHWnd;	// SdlGameEngine's window (PosixMain.cpp)
	extern Bool ApplicationIsBorderless;

	if( ApplicationHWnd == NULL || ( TheGlobalData && TheGlobalData->m_headless ) )
		return;

	ApplicationIsBorderless = ( mode == WINDOW_MODE_BORDERLESS );
	if( TheW3DWindowFrameHook != NULL )
		TheW3DWindowFrameHook( mode );
#endif
}

//=============================================================================
/** Give the window a client area exactly this big, wearing whatever frame it now has.  A plain
	* window goes back to the middle of its monitor, where one is born; a borderless one covers the
	* monitor from its corner. Fullscreen is not our business - D3D owns that window. */
//=============================================================================
static void sizeWindowToClient( Int mode, Int width, Int height )
{
#if defined(_WIN32)
	extern RenderWindow ApplicationHWnd;	// WinMain's HWND on Windows

	if( ApplicationHWnd == NULL || ( TheGlobalData && TheGlobalData->m_headless ) )
		return;
	if( mode == WINDOW_MODE_FULLSCREEN )
		return;

	RenderRect rect;
	rect.left = 0;
	rect.top = 0;
	rect.right = width;
	rect.bottom = height;
	::AdjustWindowRect( &rect, ::GetWindowLong( ApplicationHWnd, GWL_STYLE ), FALSE );

	const Int outerW = rect.right - rect.left;
	const Int outerH = rect.bottom - rect.top;

	const RenderRect screen = chosenMonitor().rect;
	Int x = screen.left, y = screen.top;
	if( mode == WINDOW_MODE_WINDOWED )
	{
		x += ( screen.right - screen.left - outerW ) / 2;
		y += ( screen.bottom - screen.top - outerH ) / 2;
	}

	::SetWindowPos( ApplicationHWnd,
									( mode == WINDOW_MODE_WINDOWED ) ? HWND_TOP : HWND_TOPMOST,
									x, y, outerW, outerH, SWP_NOACTIVATE );
#else
	extern RenderWindow ApplicationHWnd;	// SdlGameEngine's window (PosixMain.cpp)

	if( ApplicationHWnd == NULL || ( TheGlobalData && TheGlobalData->m_headless ) )
		return;
	if( mode == WINDOW_MODE_FULLSCREEN )
		return;

	if( TheW3DWindowSizeHook != NULL )
		TheW3DWindowSizeHook( mode, width, height, chosenMonitor().rect );
#endif
}

//=============================================================================
// GlobalData carries the whole chain by default and -dx11post replaces it, "off" included.  FXAA is
// always in the default, and the chain leaves it out by itself while the scene is multisampled.
static void pushDirect3D11PostChain( void )
{
	// Classic graphics is the game's own picture, which is what -d3d9 draws: hard edged sprites.
	RenderParticles::AllowEnhancements( !TheGlobalData->m_classicGraphics );
	// and its own looks for the power outage, the EMP and the two stealth states
	RenderEffects::AllowDrawEffects( !TheGlobalData->m_classicGraphics );
	const AsciiString & requested = TheGlobalData->m_direct3D11PostChain;
	if( !Direct3D11_Post_Chain( requested.str() ) && !requested.isEmpty() )
	{
		DEBUG_LOG(( "-dx11post: '%s' names no effect this build has, so no chain runs\n", requested.str() ));
	}
}

//=============================================================================
// The texture filter and anisotropy W3DDisplay::init pushed into WW3D2, or followTextureFilter since.
static Int s_pushedTextureFilter = -1;
static Int s_pushedAnisotropy = -1;

// The options menu writes the two GlobalData fields on Accept; WW3D2 cannot read them, so the
// picture follows them here.  Set_Texture_Filter rebuilds the filter table and puts the sampler's
// anisotropy on every stage, which both renderers read at their next texture apply.
static void followTextureFilter( void )
{
	const Int filter = TheGlobalData->m_textureFilterMode;
	const Int anisotropy = TheGlobalData->m_anisotropyLevel;
	if( filter == s_pushedTextureFilter && anisotropy == s_pushedAnisotropy )
		return;
	s_pushedTextureFilter = filter;
	s_pushedAnisotropy = anisotropy;
	TextureFilterClass::_Set_Requested_Anisotropy( (unsigned int)anisotropy );
	WW3D::Set_Texture_Filter( filter );
	DEBUG_LOG(( "TEXTURE FILTER now %d, anisotropy %d\n", filter, anisotropy ));
}

/** Set resolution of display */
//=============================================================================
Bool W3DDisplay::setDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed )
{
	extern Bool ApplicationIsBorderless;

	// WW3D2 cannot see GlobalData, so a vsync change has to be pushed in before the reset below
	// the way the sample count is pushed in before the device exists.  The monitor too: a fullscreen
	// game changes that monitor's mode and nobody else's.
	if( TheGlobalData )
	{
		DX8Wrapper::Set_Requested_VSync( TheGlobalData->m_vsync != FALSE );
		Direct3D11_Set_VSync( TheGlobalData->m_vsync != FALSE );
		DX8Wrapper::Set_Requested_Fullscreen_Keep_Aspect( TheGlobalData->m_fullscreenScaling == FULLSCREEN_SCALING_KEEP_ASPECT );
		pushDirect3D11PostChain();
	}
	DX8Wrapper::Set_Requested_Monitor( chosenMonitor().device );

	//
	// Which of the three the window is wearing, and which it is being asked for.  The test cannot be
	// on the windowed flag alone: borderless and windowed are both windowed devices and differ only
	// in the frame, so a switch between those two would look like no change at all and the caption
	// would stay on a window covering the display.
	//
	const Bool wasWindowed = getWindowed();
	W3DParticleSystemManager::releaseCloudResources();
	const Int wasMode = wasWindowed
											? ( ApplicationIsBorderless ? WINDOW_MODE_BORDERLESS : WINDOW_MODE_WINDOWED )
											: WINDOW_MODE_FULLSCREEN;
	const Int mode = windowed
									 ? ( ( TheGlobalData && TheGlobalData->m_windowMode == WINDOW_MODE_BORDERLESS )
											 ? WINDOW_MODE_BORDERLESS : WINDOW_MODE_WINDOWED )
									 : WINDOW_MODE_FULLSCREEN;

	//
	// Windowed against fullscreen is a different device rather than a resize, and
	// Set_Device_Resolution says so itself - "TODO: support changing windowed status" - by quietly
	// resetting the old one and returning success.  So the mode dropdown used to take a restart.
	// Set_Render_Device with reset_device is the call that rebuilds the device, the same one the
	// alt-tab handler above uses; the window's frame goes on first, because the resize inside it
	// measures whatever frame the window is wearing.
	//
	if( mode != wasMode )
	{
		//
		// Which way round the frame and the device go depends on which way we are travelling.
		//
		// Into fullscreen, the frame comes off first: the resize inside Set_Render_Device measures
		// whatever frame the window is wearing.  Coming *out* of fullscreen it is the other way
		// round, and this is not a preference.  While the device still owns the display, hanging a
		// caption on its window loses the device, and Reset_Device answers a lost device by
		// returning false without trying - so the switch failed, the fallback put fullscreen back,
		// and the mode dropdown looked like it did nothing at all in that one direction.
		//
		const Bool leavingFullscreen = ( wasMode == WINDOW_MODE_FULLSCREEN );

		if( !leavingFullscreen )
			applyWindowFrame( mode );

		Bool ok = ( WW3D_ERROR_OK == WW3D::Set_Render_Device( WW3D::Get_Render_Device(), xres, yres,
																												 bitdepth, windowed, true, true, true ) );
		if( ok == FALSE )
		{
			// a device that was lost for a moment cannot be reset until it is not; one more go
			ok = ( WW3D_ERROR_OK == WW3D::Set_Render_Device( WW3D::Get_Render_Device(), xres, yres,
																											 bitdepth, windowed, true, true, true ) );
		}

		if( ok )
		{
			if( leavingFullscreen )
				applyWindowFrame( mode );

			sizeWindowToClient( mode, xres, yres );

			Render2DClass::Set_Screen_Resolution( RectClass( 0, 0, xres, yres ) );
			Display::setDisplayMode( xres, yres, bitdepth, windowed );

			DEBUG_LOG(( "Window mode %d -> %d at %dx%d\n", wasMode, mode, xres, yres ));
			return TRUE;
		}

		// the device is still the old one, so put the frame back on the window that goes with it
		DEBUG_LOG(( "Window mode %d -> %d refused by the device; staying put\n", wasMode, mode ));
		applyWindowFrame( wasMode );
		WW3D::Set_Render_Device( WW3D::Get_Render_Device(), getWidth(), getHeight(), getBitDepth(),
														 wasWindowed, true, true, true );
		sizeWindowToClient( wasMode, getWidth(), getHeight() );
		Render2DClass::Set_Screen_Resolution( RectClass( 0, 0, getWidth(), getHeight() ) );
		Display::setDisplayMode( getWidth(), getHeight(), getBitDepth(), wasWindowed );
		return FALSE;
	}

	if (WW3D_ERROR_OK == WW3D::Set_Device_Resolution(xres,yres,bitdepth,windowed,true))
	{
		// the resize above keeps the window's corner, which is on the old monitor when the options
		// menu has just picked another one
		sizeWindowToClient( mode, xres, yres );
		Render2DClass::Set_Screen_Resolution(RectClass(0, 0, xres, yres));
		Display::setDisplayMode(xres, yres, bitdepth, windowed);
		return TRUE;
	}

	//set back to the original mode.
	WW3D::Set_Device_Resolution(getWidth(),getHeight(),getBitDepth(),getWindowed(), true);
	Render2DClass::Set_Screen_Resolution(RectClass(0, 0, getWidth(),getHeight()));
	Display::setDisplayMode(getWidth(),getHeight(),getBitDepth(), getWindowed());
	return FALSE;	//did not change to a new mode.
}

/** Set width of display */
//=============================================================================
void W3DDisplay::setWidth( UnsignedInt width )
{

	// extending functionality
	Display::setWidth( width );

	// our 2D renderer will use mapping coords to make (0,0) the upper left
	// of the screen with (width,height) at the lower right
	m_2DRender->Set_Coordinate_Range( RectClass( 0, 0, getWidth(), getHeight() ) );

}  // end set width

// W3DDisplay::setHeight ======================================================
/** Set height of display */
//=============================================================================
void W3DDisplay::setHeight( UnsignedInt height )
{

	// extending functionality
	Display::setHeight( height );

	// our 2D renderer will use mapping coords to make (0,0) the upper left
	// of the screen with (width,height) at the lower right
	m_2DRender->Set_Coordinate_Range( RectClass( 0, 0, getWidth(), getHeight() ) );

}  // end set height

// W3DDisplay::initAssets =====================================================
/** */
//=============================================================================
void W3DDisplay::initAssets( void )
{

}  // end initAssets

// W3DDisplay::init3DScene ====================================================
/** */
//=============================================================================
void W3DDisplay::init3DScene( void )
{

}  // end init3DScene

// W3DDisplay::init2DScene ====================================================
/** This is the 2D scene, you can use it to draw on a 2D plane over the
	* 3D background */
//=============================================================================
void W3DDisplay::init2DScene( void )
{

}  // end init2DScene

// W3DDisplay::init ===========================================================
/** Initialize or re-initialize the W3D display system.  Here we need to
  * create our window, and get our 3D hardware setup and online */
//=============================================================================
void W3DDisplay::init( void )
{

	//
	// call our base class init, this method should be able to handle re-entry
	// with its own logic
	//
	Display::init();

	// handle re-entry for ourselves
	if( m_initialized )
	{

		/// @todo W3DDisplay needs RE-init logic!
		return;

	}  // end if
	// Override the W3D File system
	TheW3DFileSystem = NEW W3DFileSystem;

	// init the Westwood math library
	WWMath::Init();

	// create our 3D interface scene
	m_3DInterfaceScene = NEW_REF( RTS3DInterfaceScene, () );
	m_3DInterfaceScene->Set_Ambient_Light( Vector3( 1, 1, 1 ) );

	// create our 2D scene
	m_2DScene = NEW_REF( RTS2DScene, () );
	m_2DScene->Set_Ambient_Light( Vector3( 1, 1, 1 ) );

	// create our 3D scene
	m_3DScene =NEW_REF( RTS3DScene, () );
#if defined(_DEBUG) || defined(_INTERNAL)
	if( TheGlobalData->m_wireframe )
		m_3DScene->Set_Polygon_Mode( SceneClass::LINE );
#endif
//============================================================================
	// m_myLight = NEW_REF
//============================================================================
	Int lindex;
	for (lindex=0; lindex<TheGlobalData->m_numGlobalLights; lindex++) 
	{	m_myLight[lindex] = NEW_REF( LightClass, (LightClass::DIRECTIONAL) );
	}

	setTimeOfDay( TheGlobalData->m_timeOfDay );	//set each light to correct values for given time

	for (lindex=0; lindex<TheGlobalData->m_numGlobalLights; lindex++) 
	{	m_3DScene->setGlobalLight( m_myLight[lindex], lindex );
	}

#ifdef SAMPLE_DYNAMIC_LIGHT
	theDynamicLight = NEW_REF(W3DDynamicLight, ());
	Real red = 1;
	Real green = 1;
	Real blue = 0;
	if(red==0 && blue==0 && green==0) {
		red = green = blue = 1;
	}
	theDynamicLight->Set_Ambient( Vector3( red, green, blue ) );
	theDynamicLight->Set_Diffuse( Vector3( red, green, blue) );
	theDynamicLight->Set_Position(Vector3(0, 0, 4));
	theDynamicLight->Set_Far_Attenuation_Range(1, 8);
	// Note: Don't Add_Render_Object dynamic lights. 
	m_3DScene->addDynamicLight( theDynamicLight );
#endif

	// create a new asset manager
	m_assetManager = NEW W3DAssetManager;	
	m_assetManager->Register_Prototype_Loader(&_ParticleEmitterLoader );
	m_assetManager->Register_Prototype_Loader(&_AggregateLoader);
	m_assetManager->Set_WW3D_Load_On_Demand( true );


	if (TheGlobalData->m_incrementalAGPBuf)
	{
		SortingRendererClass::SetMinVertexBufferSize(1);
	}
	if (WW3D::Init( ApplicationHWnd ) != WW3D_ERROR_OK)
	{
		DEBUG_LOG(("W3DDisplay::init - Direct3D did not start: %s\n", DX8Wrapper::Get_Device_Failures()));
		throw ERROR_INVALID_D3D;	//failed to initialize.  User probably doesn't have DX 8.1
	}

	// The sorting pool's depth pass and batch copy split across the job pool.  WW3D2 cannot see it,
	// so it is handed over here; parallel_for runs inline when the pool has no workers.
	SortingRendererClass::Set_Parallel_For( JobSystem::parallel_for );

	WW3D::Set_Prelit_Mode( WW3D::PRELIT_MODE_LIGHTMAP_MULTI_PASS );
	WW3D::Set_Collision_Box_Display_Mask(0x00);	///<set to 0xff to make collision boxes visible
	WW3D::Enable_Static_Sort_Lists(true);
	WW3D::Set_Thumbnail_Enabled(false);
	// The bias is half a pixel taken off every 2D vertex, and it makes text look good on Direct3D 9
	// because a pixel's centre sits at an integer screen coordinate there.  It stays on under the
	// Direct3D 11 backend as well: that backend shifts its viewport half a pixel instead, so a
	// vertex lands where Direct3D 9 lands it and the bias means the same thing on both.  Turning it
	// off there as well was tried, and with the viewport shift in place it moves the 2D layer twice.
	WW3D::Set_Screen_UV_Bias( TRUE );
	WW3D::Set_Texture_Bitdepth(32);
			
	setWindowed( TheGlobalData->m_windowed );

	// create a 2D renderer helper
	m_2DRender = NEW Render2DClass;
	DEBUG_ASSERTCRASH( m_2DRender, ("Cannot create Render2DClass") );

	// set our default width and height and bit depth
	/// @todo we should set this according to options read from a file
	setWidth( TheGlobalData->m_xResolution );
	setHeight( TheGlobalData->m_yResolution );
	setBitDepth( W3D_DISPLAY_DEFAULT_BIT_DEPTH );

	// Multisampling has to be known before the device exists, and WW3D2 cannot read GlobalData, so
	// the sample count is handed to it here.  msaaSamplesForLevel turns the stored index into 0, 2,
	// 4, 8 or 16; the device degrades an unsupported one on its own.  While Direct3D 11 presents,
	// the Direct3D 9 frame is never shown, so its samples would be memory spent on nothing: the
	// count goes to the Direct3D 11 scene instead, which drops its FXAA while it has samples.
	// The Graphics API option, read once here; -d3d9 has already turned the flag off for its run.
#if defined(_WIN32)
	if( TheGlobalData->m_graphicsApi == GRAPHICS_API_D3D9 )
		TheWritableGlobalData->m_direct3D11 = FALSE;
#endif
	DX8Wrapper::Set_Requested_MultiSample_Level( TheGlobalData->m_direct3D11
		? 0 : msaaSamplesForLevel( TheGlobalData->m_msaaLevel ) );
	Direct3D11_Set_Sample_Count( msaaSamplesForLevel( TheGlobalData->m_msaaLevel ) );
	DX8Wrapper::Set_Requested_VSync( TheGlobalData->m_vsync != FALSE );
	Direct3D11_Set_VSync( TheGlobalData->m_vsync != FALSE );
	DX8Wrapper::Set_Requested_Monitor( chosenMonitor().device );
	DX8Wrapper::Set_Requested_Fullscreen_Keep_Aspect( TheGlobalData->m_fullscreenScaling == FULLSCREEN_SCALING_KEEP_ASPECT );

	// Same reason: WW3D2 cannot see GlobalData, so the backend choice is pushed in from here.  The
	// fixed-function probe and the generated combiner shaders are always on.
	FixedFunctionProbe_Enable( true );
	CombinerShaders_Enable( true );
	Direct3D11_Enable( TheGlobalData->m_direct3D11 != FALSE );
	Direct3D11_Present_Enable( TheGlobalData->m_direct3D11 != FALSE );
	Direct3D11_Dump_Programs_To( TheGlobalData->m_direct3D11DumpPath.str() );
	// The compiled-program cache is the player's, like Options.ini: an installed game cannot write
	// next to its exe, and the shipped programs there are read-only anyway.
	Direct3D11_Set_Shader_Cache_Directory( TheGlobalData->getPath_UserData().str() );
	pushDirect3D11PostChain();
	// Classic graphics is read here once and not again: a tile size cannot change under a loaded
	// map.  The menu says the setting waits for the next launch.
	// Before any map is read: every tile and the atlas are sized by it.  A headless run draws no
	// ground, so it keeps EA's tile and the memory, and classic graphics keeps EA's tile to look it.
	// Nor is there a bigger tile to draw without the HD ground (HD Textures off, or the add-on not
	// installed): the shipped tile stretched to twice its size wraps at its own edge and lines every
	// tile border, for four times the atlas memory.
	FilenameList hdTiles;
	TheFileSystem->getFileListInDirectory( AsciiString( TERRAIN_HD_TGA_DIR_PATH ), AsciiString( "*.tga" ), hdTiles, FALSE );
	TheTilePixelExtent = (TheGlobalData->m_headless || TheGlobalData->m_classicGraphics || hdTiles.empty())
		? SOURCE_TILE_PIXEL_EXTENT : MAX_TILE_PIXEL_EXTENT;
	DEBUG_LOG(( "W3DDisplay::init - ground tiles %d pixels, %d HD tiles to draw them from\n", TheTilePixelExtent, (Int)hdTiles.size() ));

	// Same problem, same answer: the filter table is built the moment the device exists and WW3D2
	// cannot see GlobalData, so the player's texture filtering goes in here. Nothing in the game
	// ever called Set_Texture_Filter, so before this the mode was whatever the WW3D2 default was.
	// A later change in the options menu is followed by followTextureFilter in draw.
	WW3D::Set_Requested_Texture_Filter( TheGlobalData->m_textureFilterMode );
	TextureFilterClass::_Set_Requested_Anisotropy( (unsigned int)TheGlobalData->m_anisotropyLevel );
	s_pushedTextureFilter = TheGlobalData->m_textureFilterMode;
	s_pushedAnisotropy = TheGlobalData->m_anisotropyLevel;

	/* -nodevice: never ask for a device at all.  D3D9 answers CreateDevice with D3DERR_DEVICELOST
		 while the workstation is locked, and init then threw ERROR_INVALID_D3D and took the run with
		 it, so an unattended measurement needed somebody logged in with the screen awake.
		 Enumeration above still happens - DX8Wrapper::Init only counts adapters and modes, which
		 works locked - so anything that asks what the hardware is still gets an answer.
		 Everything below this point is the device and the things drawn with it: the shader manager,
		 the debug display's font, the browser control.  None of it has a caller in a run that draws
		 nothing. */
	if( TheGlobalData && TheGlobalData->m_noRenderDevice )
	{
		// The subsystems the device would normally have brought up, minus the ones that are D3D
		// resources.  Every render object's constructor reaches for a preset vertex material, so
		// without these the first drawable built takes the process down.
		DX8Wrapper::Do_Onetime_Device_Independent_Inits();
		DEBUG_LOG(("W3DDisplay::init - headless: no render device, nothing will be drawn\n"));
		m_initialized = true;
		return;
	}

	/* The first try is the only one a working machine ever makes, and it is what it always was.  The
		 rest run only after a refusal, in this order, each logged with what refused it and on which
		 adapter the wrapper ended up (a refused CreateDevice on another adapter falls back to adapter 0
		 inside the wrapper, so "the adapter of try 1" is whatever it left current):
		   1. the preferred adapter, Direct3D 11 beside Direct3D 9 (or Direct3D 9 alone under -d3d9);
		   2. Direct3D 11 released and turned off, everything as -d3d9 starts, and the adapter try 1 left
		      current asked again, but only when Direct3D 11 had a device to release: the Direct3D 9 device
		      then gets a window no flip chain holds (an RX 7900 GRE refused every start for twelve
		      minutes with DEVICELOST while the chain was there, v4.2.0);
		   3. every adapter Direct3D 9 lists (one per monitor) not yet left current by a try, adapter 0
		      included, Direct3D 9 alone.
		 Try 1 waits out a held display for up to 3 s as before; every later try for 0.5 s, and no new
		 try starts past 15 s, so a machine that can make no device sees the message in about that.
		 EA's second try at 16 bits is kept off Windows only: a windowed device takes the desktop's
		 format, so on Windows it was the first try again, and every device here is windowed. */
	const UnsignedInt deviceStart = Clock_Milliseconds();
	enum { DEVICE_TRIES_MS = 15000, MAX_TRIED_ADAPTERS = 32 };
	Bool adapterTried[MAX_TRIED_ADAPTERS] = { FALSE };
	Int deviceTry = 1;
	Bool haveDevice = WW3D::Set_Render_Device( 0, getWidth(), getHeight(), getBitDepth(), getWindowed(), true ) == WW3D_ERROR_OK;
#if !defined(_WIN32)
	if( !haveDevice )
	{
		// Getting the device at the default bit depth (32) didn't work, so try
		// getting a 16 bit display.  (Voodoo 1-3 only supported 16 bit.) jba.
		setBitDepth( 16 );
		haveDevice = WW3D::Set_Render_Device( 0, getWidth(), getHeight(), getBitDepth(), getWindowed(), true ) == WW3D_ERROR_OK;
	}
#endif
	if( !haveDevice )
	{
		DX8Wrapper::Set_Device_Retries( 2 );
		if( WW3D::Get_Render_Device() >= 0 && WW3D::Get_Render_Device() < MAX_TRIED_ADAPTERS )
			adapterTried[ WW3D::Get_Render_Device() ] = TRUE;
	}
	if( !haveDevice && Direct3D11_Is_Enabled() )
	{
		const Bool hadDirect3D11 = Direct3D11_Is_Active();
		DEBUG_LOG(("W3DDisplay::init - render device try %d refused (%s, adapter %d now current): %s\n",
							 deviceTry, hadDirect3D11 ? "Direct3D 11" : "Direct3D 11 refused, Direct3D 9",
							 WW3D::Get_Render_Device(), DX8Wrapper::Get_Device_Failures()));
		DX8Wrapper::Clear_Device_Failures();
		// Everything -d3d9 would have said, so nothing later asks for a frame that is not there and no
		// later try makes a Direct3D 11 device again.
		Direct3D11_Release();
		Direct3D11_Enable( false );
		Direct3D11_Present_Enable( false );
		TheWritableGlobalData->m_direct3D11 = FALSE;
		DX8Wrapper::Set_Requested_MultiSample_Level( msaaSamplesForLevel( TheGlobalData->m_msaaLevel ) );
		if( hadDirect3D11 )
		{
			++deviceTry;
			haveDevice = WW3D::Set_Render_Device( -1, getWidth(), getHeight(), getBitDepth(), getWindowed(), true ) == WW3D_ERROR_OK;
		}
	}
	for( Int adapter = 0; !haveDevice && adapter < WW3D::Get_Render_Device_Count() && adapter < MAX_TRIED_ADAPTERS; ++adapter )
	{
		if( WW3D::Get_Render_Device() >= 0 && WW3D::Get_Render_Device() < MAX_TRIED_ADAPTERS )
			adapterTried[ WW3D::Get_Render_Device() ] = TRUE;
		if( adapterTried[ adapter ] )
			continue;
		if( Clock_Milliseconds() - deviceStart > DEVICE_TRIES_MS + DX8Wrapper::Get_Hidden_Wait_Ms() )
			break;
		DEBUG_LOG(("W3DDisplay::init - render device try %d refused (Direct3D 9, adapter %d now current): %s\n",
							 deviceTry, WW3D::Get_Render_Device(), DX8Wrapper::Get_Device_Failures()));
		DX8Wrapper::Clear_Device_Failures();
		++deviceTry;
		DX8Wrapper::Select_Render_Device( adapter );
		haveDevice = WW3D::Set_Render_Device( -1, getWidth(), getHeight(), getBitDepth(), getWindowed(), true ) == WW3D_ERROR_OK;
	}
	DX8Wrapper::Set_Device_Retries( 12 );
	if( !haveDevice )
	{
		// WW3D2 logs nothing in a shipping build, so this line is all a crash report has to go on.
		DEBUG_LOG(("W3DDisplay::init - no render device at %dx%d: %u adapters, %d usable, %d tries in %u ms; %s\n",
							 getWidth(), getHeight(),
							 DX8Wrapper::_Get_D3D() ? DX8Wrapper::_Get_D3D()->GetAdapterCount() : 0u,
							 WW3D::Get_Render_Device_Count(), deviceTry, Clock_Milliseconds() - deviceStart,
							 DX8Wrapper::Get_Device_Failures()));

		WW3D::Shutdown();
		WWMath::Shutdown();
		throw ERROR_INVALID_D3D;	// GameEngine::init shows ERROR:D3DFailureMessage, what the player can try
	}
	if( deviceTry > 1 )
	{
		DEBUG_LOG(("W3DDisplay::init - render device on try %d (adapter %d) after %u ms\n",
							 deviceTry, WW3D::Get_Render_Device(), Clock_Milliseconds() - deviceStart));
	}

	// Which backend draws what is on screen.  d3d9.dll is loaded either way, because the Direct3D 9
	// device is always made and the Direct3D 11 one mirrors it, so the loaded dll says nothing.
#if defined(_WIN32)
	DEBUG_LOG(("W3DDisplay::init - renderer runtime: %s\n",
						 Direct3D11_Present_Is_Enabled() ? "Direct3D 11"
						                                 : "Direct3D 9"));
	DEBUG_LOG(("W3DDisplay::init - D3DX: %s\n", D3DX9_Runtime_Name()));
#else
	DEBUG_LOG(("W3DDisplay::init - renderer runtime: the POSIX Direct3D 9 device (posixd3d9)\n"));
	// On Windows Set_Render_Device's resize_window gives the window a client area of the resolution;
	// off Windows dx8wrapper leaves the window to its owner, so the display asks for that here.
	{
		extern Bool ApplicationIsBorderless;
		sizeWindowToClient( getWindowed() ? ( ApplicationIsBorderless ? WINDOW_MODE_BORDERLESS : WINDOW_MODE_WINDOWED )
																			: WINDOW_MODE_FULLSCREEN,
												getWidth(), getHeight() );
	}
#endif
	// multisampling is opt-in with "-msaa" / "-msaa N" and silently degrades to whatever the
	// device supports, so log what was actually granted, by whichever device presents
	DEBUG_LOG(("W3DDisplay::init - multisampling: %ux\n", Direct3D11_Present_Is_Enabled()
		? Direct3D11_Sample_Count() : DX8Wrapper::Get_MultiSample_Level()));
#if defined(_WIN32)
	DEBUG_LOG(("W3DDisplay::init - vsync: %s\n", DX8Wrapper::Get_Requested_VSync() ? "on" : "off"));
#else
	// The POSIX device never reads D3D9's presentation interval: SdlGpuFrame claims the window with SDL's
	// defaults, whose present mode is VSYNC.  So "off" was only the request, and read as the truth it sent a
	// 119 fps reading (a locked session: no drawable) looking for a vsync bug.
	DEBUG_LOG(("W3DDisplay::init - vsync: always on (the SDL GPU swapchain's VSYNC; D3D9 asked for %s, which is not used;"
		" -offscreen paces by ZH_OFFSCREEN_HZ instead)\n", DX8Wrapper::Get_Requested_VSync() ? "on" : "off"));
#endif
	DEBUG_LOG(("W3DDisplay::init - present: %s\n", DX8Wrapper::Is_Flip_Present() ? "flip" : "discard"));
	if (Direct3D11_Present_Is_Enabled())
		DEBUG_LOG(("W3DDisplay::init - dx11 swap chain: %s%s\n",
							 Direct3D11_Can_Tear() ? "flip, tearing allowed" : "blt, held to the refresh",
							 Direct3D11_Has_Frame_Wait() ? ", the frame waits for room in its queue" : ""));
	DEBUG_LOG(("W3DDisplay::init - adapter: %s\n",
						 WW3D::Get_Render_Device_Name(WW3D::Get_Render_Device())));
	{
		const char *lodName = "off";
		if (TheGameLODManager && TheGlobalData && TheGlobalData->isDynamicLODEnabled())
		{
			const DynamicGameLODLevel lod = TheGameLODManager->getDynamicLODLevel();
			if (lod >= DYNAMIC_GAME_LOD_LOW && lod < DYNAMIC_GAME_LOD_COUNT)
				lodName = TheGameLODManager->getDynamicGameLODLevelName(lod);
		}
		DEBUG_LOG(("W3DDisplay::init - quality: filter %d aniso %d particles %d (in force %d) shadows vol %d decal %d trees %d heat %d dynamicLOD %s\n",
							 TheGlobalData ? TheGlobalData->m_textureFilterMode : -1,
							 TheGlobalData ? TheGlobalData->m_anisotropyLevel : -1,
							 TheGlobalData ? TheGlobalData->m_maxParticleCount : -1,
							 TheGlobalData ? TheGlobalData->getEffectiveParticleCap() : -1,
							 TheGlobalData ? (Int)TheGlobalData->m_useShadowVolumes : -1,
							 TheGlobalData ? (Int)TheGlobalData->m_useShadowDecals : -1,
							 TheGlobalData ? (Int)TheGlobalData->m_useTrees : -1,
							 TheGlobalData ? (Int)TheGlobalData->m_useHeatEffects : -1,
							 lodName));
	}

	//Check if level was never set and default to setting most suitable for system.
	if (TheGameLODManager->getStaticLODLevel() == STATIC_GAME_LOD_UNKNOWN)
		TheGameLODManager->setStaticLODLevel(TheGameLODManager->findStaticLODLevel());
	else
	{	//Static LOD level was applied during GameLOD manager init except for texture reduction
		//which needs to be applied here.
		Int txtReduction=TheWritableGlobalData->m_textureReductionFactor;
		if (txtReduction > 0)
		{		WW3D::Set_Texture_Reduction(txtReduction,32);
				//Tell LOD manager that texture reduction was applied.
				TheGameLODManager->setCurrentTextureReduction(txtReduction);
		}
	}

	// the setup this run draws: every option as it stands now the preset is in, and what ClassicGraphics took back
	logOptionCatalog();
	DEBUG_LOG(("OPTIONS in force: detail %s reduction %d particles %d volumes %d decals %d lightmap %d softwater %d scaffolds %d sway %d heat %d dynamicLOD %d trees %d; shadow map %d post chain '%s' smooth motion %d\n",
						 TheGameLODManager->getStaticGameLODLevelName(TheGameLODManager->getStaticLODLevel()),
						 TheGlobalData->m_textureReductionFactor, TheGlobalData->m_maxParticleCount,
						 (Int)TheGlobalData->m_useShadowVolumes, (Int)TheGlobalData->m_useShadowDecals,
						 (Int)TheGlobalData->m_useLightMap, (Int)TheGlobalData->m_showSoftWaterEdge, (Int)!TheGlobalData->m_useDrawModuleLOD,
						 (Int)TheGlobalData->m_useTreeSway, (Int)TheGlobalData->m_useHeatEffects, (Int)TheGlobalData->m_enableDynamicLOD, (Int)TheGlobalData->m_useTrees,
						 (Int)TheGlobalData->m_shadowMap, TheGlobalData->m_direct3D11PostChain.str(), (Int)TheGlobalData->m_smoothMotion));

	if (TheGlobalData->m_displayGamma != 1.0f)
		setGamma(TheGlobalData->m_displayGamma,0.0f,1.0f,FALSE);

	initAssets();
	init2DScene();
	init3DScene();
	W3DShaderManager::init();

	// Create and initialize the debug display
	m_nativeDebugDisplay = NEW W3DDebugDisplay();
	m_debugDisplay = m_nativeDebugDisplay;
	if ( m_nativeDebugDisplay )
	{
		m_nativeDebugDisplay->init();
		GameFont *font;

		if (TheGlobalLanguageData && TheGlobalLanguageData->m_nativeDebugDisplay.name.isNotEmpty())
		{
			font=TheFontLibrary->getFont(
				TheGlobalLanguageData->m_nativeDebugDisplay.name,
				TheGlobalLanguageData->m_nativeDebugDisplay.size,
				TheGlobalLanguageData->m_nativeDebugDisplay.bold);
		}
		else
			font=TheFontLibrary->getFont( AsciiString("FixedSys"), 8, FALSE );

		m_nativeDebugDisplay->setFont( font );
		m_nativeDebugDisplay->setFontHeight( 13 );
		m_nativeDebugDisplay->setFontWidth( 9 );
	}

#if defined(_WIN32)	// the embedded browser: Windows only
	DX8WebBrowser::Initialize();
#endif

	// we're now online
	m_initialized = true;
	if( TheGlobalData->m_displayDebug )
	{
		m_debugDisplayCallback = StatDebugDisplay;
	}
}  // end init

// W3DDisplay::reset ===========================================================
/** Reset the W3D display system.  Here we need to
  * remove the objects from the previous map. */
//=============================================================================
void W3DDisplay::reset( void )
{

	Display::reset();

	// Remove all render objects.

	SceneIterator *sceneIter = m_3DScene->Create_Iterator();
	sceneIter->First();
	while(!sceneIter->Is_Done()) {
		RenderObjClass * robj = sceneIter->Current_Item();
		robj->Add_Ref();
		m_3DScene->Remove_Render_Object(robj);
		robj->Release_Ref();
		sceneIter->Next();
	}
	m_3DScene->Destroy_Iterator(sceneIter);

	m_isClippedEnabled = FALSE;

	// a preview's models hold their prototypes; the next draw makes them again
	freeModelPreviews();
	closeShowcase();
	closeUnitStage();		// the online home opens it again when it comes back

	// release any unused assets from W3D
	/// @todo really need that "scene abstraction", having this stuff in the display is icky
	m_assetManager->Release_Unused_Assets();

	if (TheWritableGlobalData)
		TheWritableGlobalData->m_drawSkyBox =0;
}

const UnsignedInt START_CUMU_FRAME = LOGICFRAMES_PER_SECOND / 2;	// skip first half-sec

/** Update a moving average of the last 30 fps measurements.  Also try to filter out temporary spikes.
	This code is designed to be used by the GameLOD sytems to determine the correct dynamic LOD setting.
*/
void W3DDisplay::updateAverageFPS(void)
{
	const Real MaximumFrameTimeCutoff = 0.5f;	//largest frame interval (seconds) we accept before ignoring it as a momentary "spike"
	const Int FPS_HISTORY_SIZE = 30;	//keep track of the last 30 frames

	static Int64 lastUpdateTime64 = 0;
	static Int historyOffset = 0;
	static Int numSamples = 0;
	static double fpsHistory[FPS_HISTORY_SIZE];

	Int64 freq64 = getPerformanceCounterFrequency();
	Int64 time64 = getPerformanceCounter();

#if defined(_DEBUG) || defined(_INTERNAL)
	if (TheGameLogic->getFrame() == START_CUMU_FRAME)
	{
		m_timerAtCumuFPSStart = time64;
	}
#endif

	Int64 timeDiff = time64 - lastUpdateTime64;

	// convert elapsed time to seconds
	double elapsedSeconds = (double)timeDiff/(double)(freq64);

	if (elapsedSeconds <= MaximumFrameTimeCutoff)	//make sure it's not a spike
	{
		// append new sameple to fps history.
		if (historyOffset >= FPS_HISTORY_SIZE)
			historyOffset = 0;

		double currentFPS = 1.0/elapsedSeconds; 
		fpsHistory[historyOffset++] = currentFPS;
		numSamples++;
		if (numSamples > FPS_HISTORY_SIZE)
			numSamples = FPS_HISTORY_SIZE;
	}

	if (numSamples)
	{	
		// determine average frame rate over our past history.
		Real average=0;
		for (Int i=0,j=historyOffset-1; i<numSamples; i++,j--)
		{
			if (j < 0)
				j=FPS_HISTORY_SIZE-1;	// wrap around to front of buffer
			average += fpsHistory[j];
		}

		m_averageFPS = average / (Real)numSamples;
	}

	lastUpdateTime64 = time64;
}

#if defined(_DEBUG) || defined(_INTERNAL)	//debug hack to view object under mouse stats
ICoord2D TheMousePos;
#endif

// W3DDisplay::gatherDebugStats ===================================================
/** Compute and display debug stats on screen */
//=============================================================================
void W3DDisplay::gatherDebugStats( void )
{
	static UnsignedInt s_framesRenderedSinceLastUpdate = 0;
	static Int64 s_lastUpdateTime64 = 0;
	static double s_timeSinceLastUpdateInSecs = 0.0;
	static Int s_drawCallsSinceLastUpdate = 0;
	static Int s_sortedPolysSinceLastUpdate = 0;

	// allocate the display strings if needed
	if( m_displayStrings[0] == NULL )
	{
		GameFont *font;
		if (TheGlobalLanguageData && TheGlobalLanguageData->m_nativeDebugDisplay.name.isNotEmpty())
		{
			font=TheFontLibrary->getFont(
				TheGlobalLanguageData->m_nativeDebugDisplay.name,
				TheGlobalLanguageData->m_nativeDebugDisplay.size,
				TheGlobalLanguageData->m_nativeDebugDisplay.bold);
		}
		else
			font = TheFontLibrary->getFont( AsciiString("FixedSys"), 8, FALSE );

		for (int i = 0; i < DisplayStringCount; i++)
		{
			if (m_displayStrings[i] == NULL)
			{
				m_displayStrings[i] = TheDisplayStringManager->newDisplayString();
				DEBUG_ASSERTCRASH( m_displayStrings[i], ("Failed to create DisplayString") );
				m_displayStrings[i]->setFont( font );
			}
		}

	}  // end if

	if (m_benchmarkDisplayString == NULL)
	{
		GameFont *thisFont = TheFontLibrary->getFont( AsciiString("FixedSys"), 8, FALSE );
		m_benchmarkDisplayString = TheDisplayStringManager->newDisplayString();
		DEBUG_ASSERTCRASH( m_benchmarkDisplayString, ("Failed to create DisplayString") );
		m_benchmarkDisplayString->setFont( thisFont );
	}

	++s_framesRenderedSinceLastUpdate;
  s_drawCallsSinceLastUpdate += Debug_Statistics::Get_Draw_Calls();
	s_sortedPolysSinceLastUpdate += Debug_Statistics::Get_Sorting_Polygons();

	Int64 freq64 = getPerformanceCounterFrequency();
	Int64 time64 = getPerformanceCounter();

	s_timeSinceLastUpdateInSecs = ((double)(time64 - s_lastUpdateTime64) / (double)(freq64));

#ifdef EXTENDED_STATS
		static FILE *pListFile = NULL;
		static Int64 lastFrameTime=0;
		static samples = 0;
		if (pListFile == NULL) {
			pListFile = fopen("FrameRateLog.txt", "w");
		}
		samples++;
		if (pListFile && lastFrameTime && samples<100) {
			float timeSinceLastFrame = (float)((double)(time64-lastFrameTime) / (double)(freq64));
			fprintf(pListFile, "%d ", (int)(1/timeSinceLastFrame));
		}
		lastFrameTime = time64;
#endif

	// we update stats on a delay
	const Real UPDATE_RATE_SECS = 2.0;
	if( s_timeSinceLastUpdateInSecs >= UPDATE_RATE_SECS || TheGlobalData->m_constantDebugUpdate )
	{	
		UnicodeString unibuffer, unibuffer2;
		UnicodeString fpsString;
			
		// setup texture stats
		Debug_Statistics::Record_Texture_Mode(Debug_Statistics::RECORD_TEXTURE_SIMPLE/*RECORD_TEXTURE_NONE*/);

		// frames per second	
		double fps = (Real)s_framesRenderedSinceLastUpdate / s_timeSinceLastUpdateInSecs;
		double drawsPerFrame = Debug_Statistics::Get_Draw_Calls(); //(Real)s_drawCallsSinceLastUpdate / (Real)s_framesRenderedSinceLastUpdate;
		double sortPolysPerFrame = Debug_Statistics::Get_Sorting_Polygons();  //(Real)s_sortedPolysSinceLastUpdate / (Real)s_framesRenderedSinceLastUpdate;
		double skinDrawsPerFrame = Debug_Statistics::Get_DX8_Skin_Renders();

		if (fps<0.1) fps = 0.1;

		double ms = 1000.0f/fps;


#if defined(_DEBUG) || defined(_INTERNAL)
		double cumuTime = ((double)(time64 - m_timerAtCumuFPSStart) / (double)(freq64));
		if (cumuTime < 0.0) cumuTime = 0.0;
		Int numFrames = (Int)TheGameLogic->getFrame() - (Int)START_CUMU_FRAME;
		double cumuFPS = (numFrames > 0 && cumuTime > 0.0) ? (numFrames / cumuTime) : 0.0;
		double skinPolysPerFrame = Debug_Statistics::Get_DX8_Skin_Polygons();

		Int LOD = TheGlobalData->m_terrainLOD;
		//unibuffer.format( L"FPS: %.2f, %.2fms mapLOD=%d [cumu FPS=%.2f] draws: %.2f sort: %.2f", fps, ms, LOD, cumuFPS, drawsPerFrame,sortPolysPerFrame);
		if (TheGlobalData->m_useFpsLimit) 
				unibuffer.format( u"%.2f/%d FPS, ", fps, TheGameEngine->getFramesPerSecondLimit());
		else
				unibuffer.format( u"%.2f FPS, ", fps);

		unibuffer2.format( u"%.2fms [cumuFPS=%.2f] draws: %d skins: %d sortP: %d skinP: %d LOD %d", ms, cumuFPS, (Int)drawsPerFrame,(Int)skinDrawsPerFrame,(Int)sortPolysPerFrame, (Int)skinPolysPerFrame, LOD);
		unibuffer.concat(unibuffer2);
#else
		//Int LOD = TheGlobalData->m_terrainLOD;
		//unibuffer.format( L"FPS: %.2f, %.2fms mapLOD=%d draws: %.2f sort %.2f", fps, ms, LOD, drawsPerFrame,sortPolysPerFrame);
		unibuffer.format( u"FPS: %.2f, %.2fms draws: %.2f skins: %.2f sort %.2f", fps, ms, drawsPerFrame,skinDrawsPerFrame,sortPolysPerFrame);
		if (TheGlobalData->m_useFpsLimit) 
		{
			unibuffer2.format(u", FPSLock %d",TheGlobalData->m_framesPerSecondLimit);
			unibuffer.concat(unibuffer2);
		}
#endif

		fpsString.format( u"FPS: %.2f", fps);
		m_benchmarkDisplayString->setText( fpsString );

		Int polyPerFrame = Debug_Statistics::Get_DX8_Polygons();

#ifdef EXTENDED_STATS
		static float gameOverheadMS = 0.0f;
		static float consoleMS = 0.0f;
		static float threeDOverheadMS = 0.0f;
		static float terrainMS = 0.0f;
		static float objectMS = 0.0f;
		static float overlapMS = 0.0f;
		static int  extendedStats = 0;
		const int SHOW_STATS_TIME=12; // show extended stats for 5 cycles == 10 seconds.
		static enum {disabled, sync, gameOverhead, console, threeDOverhead, terrain, objects, overlap, normal} statMode = disabled;

		if (statMode == sync) {
			extendedStats = SHOW_STATS_TIME;
			statMode = gameOverhead;
		} else if (statMode == gameOverhead) {
			gameOverheadMS = ms;
			statMode = console;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = false;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == console) {
			consoleMS = ms;
			statMode = threeDOverhead;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == threeDOverhead) {				 
			threeDOverheadMS = ms;
			statMode = terrain;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == terrain) {
			terrainMS = ms;
			statMode = objects;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == objects) {
			objectMS = ms;
			statMode = overlap;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableWater = false;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_sleepTime = (int)(terrainMS);
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == overlap) {
			overlapMS = ms;
			statMode = normal;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableWater = false;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_sleepTime = 0;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == normal) {
			overlapMS = (ms + ((int)terrainMS) - overlapMS );
			statMode = disabled;
			extendedStats = SHOW_STATS_TIME;

			// Done collecting stats. Re-enable stuff
			DX8Wrapper::stats.m_disableConsole = false;
			DX8Wrapper::stats.m_debugLinesToShow = -1;
		} else if (!DX8Wrapper::stats.m_showingStats) {
			// start collecting extended info. 
			DX8Wrapper::stats.m_showingStats = true;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
			statMode = sync;
			gameOverheadMS = 0.0f;
			threeDOverheadMS = 0.0f;
			terrainMS = 0.0f;
			objectMS = 0.0f;
		}
		if (statMode != disabled) {
			unibuffer.format(u"FPS: %.2f, %.2fms - Collecting extended stats.", fps, ms);
		} else if (extendedStats>0) {
			extendedStats--;
			unibuffer.format( u"FPS: %.2f, %.2fms - OH %.2fms, Console %.2fms, 3D OH %.2fms, Terrain %.2fms, Obs %.2fms, CPU %.2fms", 
				fps, ms, gameOverheadMS, consoleMS, threeDOverheadMS, terrainMS, objectMS, overlapMS);
			if (extendedStats==SHOW_STATS_TIME-2) {
				char bufferA[ 256 ];
				sprintf( bufferA, "FPS: %.2f, %.2fms - OH %.2fms, Console %.2fms, 3D OH %.2fms, Terrain %.2fms, Obs %.2fms, CPU %.2fms\n", 
					fps, ms, gameOverheadMS, consoleMS, threeDOverheadMS, terrainMS, objectMS, overlapMS);
				::OutputDebugString(bufferA);
				if (pListFile) {
					fprintf(pListFile, "\n%s", bufferA);
				}				
				sprintf( bufferA, "Polygons: per frame %d, per second %d\n", polyPerFrame,
						(Int)(polyPerFrame*fps));
				::OutputDebugString(bufferA);
				if (pListFile) {
					fprintf(pListFile, "%s", bufferA);
					fflush(pListFile);
				}				
			}
		} 
 		if (pListFile) {
			fprintf(pListFile, "\nFPS: %.2f, %.2fms\n", fps, ms);
			fflush(pListFile);
		}				
		if (pListFile) {
			samples = 0;
			if (statMode != disabled) {
				fprintf(pListFile, "Stat%d-", statMode);
			} 
		}				

#endif
		// check for debug D3D
		Bool debugD3D=false;
#if defined(_WIN32)	// the Direct3D debug runtime is a registry switch, and Windows's
		RegistryClass registry ("Software\\Microsoft\\Direct3d");
		if (registry.Is_Valid ()) {
			if (registry.Get_Int ("LoadDebugRuntime", 0) == 1) {
				debugD3D = true;
			}
		}
#endif
		if (debugD3D) {
			unibuffer.concat(u", DEBUG D3D");
		}
#ifdef _DEBUG
		unibuffer.concat(u", DEBUG app");
#endif

		m_displayStrings[FPS]->setText( unibuffer );

		// Actual GameLogic frame number
		unibuffer.format(u"Frame: %d", TheGameLogic->getFrame());
		m_displayStrings[Frame]->setText( unibuffer );

		// polygons this frame	
		unibuffer.format( u"Polygons: per frame %d, per second %d", polyPerFrame,
				(Int)(polyPerFrame*fps));
		m_displayStrings[Polygons]->setText( unibuffer );

		// vertices this frame
		unibuffer.format( u"Vertices: %d", Debug_Statistics::Get_DX8_Vertices() );
		m_displayStrings[Vertices]->setText( unibuffer );		

		//
		// I'm adjusting the texture memory usage counter by subtracting 
		// out the terrain alpha texture (since it's really == terrain texture).
		//
		unibuffer.format( u"Video RAM: %d", Debug_Statistics::Get_Record_Texture_Size() - 1376256 );
		m_displayStrings[VideoRam]->setText( unibuffer );

		s_lastUpdateTime64 = time64;
		s_timeSinceLastUpdateInSecs = 0.0f;
		s_framesRenderedSinceLastUpdate = 0;
		s_drawCallsSinceLastUpdate = 0;
		s_sortedPolysSinceLastUpdate = 0;

		// terrain stats
		unibuffer.format( u"3-Way Blends: %d/%d, Shoreline Blends: %d/%d", TheTerrainRenderObject->getNumExtraBlendTiles(TRUE),
			TheTerrainRenderObject->getNumExtraBlendTiles(FALSE),
			TheTerrainRenderObject->getNumShoreLineTiles(TRUE),
			TheTerrainRenderObject->getNumShoreLineTiles(FALSE));
		m_displayStrings[TerrainStats]->setText( unibuffer );

		// misc debug info
		Coord3D camPos;
		TheTacticalView->getPosition(&camPos);
		Real zoom = TheTacticalView->getZoom();
		Real pitch = TheTacticalView->getPitch();
		Real FXPitch = TheTacticalView->getFXPitch();
		Real angle = TheTacticalView->getAngle();
		Real FOV = TheTacticalView->getFieldOfView();
		//Real desiredHeight = TheTacticalView->getHeightAboveGround();
		Real terrainHeight = TheTacticalView->getTerrainHeightUnderCamera();
		Real actualHeightAboveGround = TheTacticalView->getCurrentHeightAboveGround();

		unibuffer.format( u"Camera zoom: %g, pitch: %g/%g, yaw: %g, pos: %g, %g, %g, FOV: %g\n       Height above ground: %g Terrain height: %g",
												zoom,
												pitch,
												FXPitch,
												angle,
												camPos.x, camPos.y, camPos.z,
												FOV,
												/*
												zoom,
												pitch * 180.0f / PI,
												FXPitch * 180.0f / PI,
												angle * 180.0f / PI,
												camPos.x, camPos.y, camPos.z,
												FOV * 180.0f / PI,
												*/
												actualHeightAboveGround, terrainHeight );
		m_displayStrings[DebugInfo]->setText( unibuffer );

		// display the keyboard modifier and mouse states.
		unibuffer.format( u"States: " );
		if( TheKeyboard->isShift() )
		{
			unibuffer.concat( u"Shift(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LSHIFT )
			{
				unibuffer.concat( u"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RSHIFT )
			{
				unibuffer.concat( u"R" );
			}
			unibuffer.concat( u") " );
		}
		if( TheKeyboard->isCtrl() )
		{
			unibuffer.concat( u"Ctrl(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LCONTROL )
			{
				unibuffer.concat( u"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RCONTROL )
			{
				unibuffer.concat( u"R" );
			}
			unibuffer.concat( u") " );
		}
		if( TheKeyboard->isAlt() )
		{
			unibuffer.concat( u"Alt(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LALT )
			{
				unibuffer.concat( u"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RALT )
			{
				unibuffer.concat( u"R" );
			}
			unibuffer.concat( u") " );
		}

		const MouseIO *mouseStatus = TheMouse->getMouseStatus();

		if( mouseStatus->leftState )
		{
			unibuffer.concat( u"LMB " );
		}
		if( mouseStatus->middleState )
		{
			unibuffer.concat( u"MMB " );
		}
		if( mouseStatus->rightState )
		{
			unibuffer.concat( u"RMB " );
		}

		Object *object = NULL;
#if defined(_DEBUG) || defined(_INTERNAL)	//debug hack to view object under mouse stats
		Drawable *draw = 	TheTacticalView->pickDrawable(&TheMousePos, FALSE, (PickType)0xffffffff );
#else
		Drawable *draw = TheGameClient->findDrawableByID( TheInGameUI->getMousedOverDrawableID() );
#endif
		if( draw  )
			object = draw->getObject();
		if( object )
		{
			unibuffer2.format( u"Moused over object: %S (%d) ", object->getTemplate()->getName().str(), object->getID() );
			unibuffer.concat( unibuffer2 );
		}
		else
		{
			unibuffer.concat( u"Moused over object: TERRAIN " );
		}
		
		m_displayStrings[ KEY_MOUSE_STATES ]->setText( unibuffer );

		//display the x and y mouse coordinates
		const MouseIO *mouseIO = TheMouse->getMouseStatus();
		Coord3D worldPos;
		if( TheTacticalView->screenToTerrain(&mouseIO->pos, &worldPos) )
			unibuffer.format( u"Mouse position: screen: (%d, %d), world: (%g, %g, %g)", mouseIO->pos.x, mouseIO->pos.y,
				worldPos.x, worldPos.y, worldPos.z);
		else
			unibuffer.format( u"Mouse position: screen: (%d, %d), world: none", mouseIO->pos.x, mouseIO->pos.y);
		m_displayStrings[MousePosition]->setText( unibuffer );
		
		//display the number of particles in the world and being displayed on screen
		Int totalParticles = TheParticleSystemManager->getParticleCount();
		Int onScreenParticleCount = TheParticleSystemManager->getOnScreenParticleCount();
		unibuffer.format( u"Particles: %d in world, %d being displayed", totalParticles, onScreenParticleCount );
		m_displayStrings[Particles]->setText( unibuffer );

		//display the number of objects in the world
		UnsignedInt objCount = TheGameLogic->getObjectCount();
		UnsignedInt objScreenCount = TheGameClient->getRenderedObjectCount();

		unibuffer.format(u"Objects: %d in world, %d being displayed", objCount, objScreenCount );
		m_displayStrings[Objects]->setText( unibuffer );

		// Network incoming bandwidth stats
		if (TheNetwork != NULL) {
			unibuffer.format(u"IN: %.2f bytes/sec, %.2f packets/sec",
				TheNetwork->getIncomingBytesPerSecond(), TheNetwork->getIncomingPacketsPerSecond());
			m_displayStrings[NetIncoming]->setText( unibuffer );

			// Network outgoing bandwidth stats
			unibuffer.format(u"OUT: %.2f bytes/sec, %.2f packets/sec",
				TheNetwork->getOutgoingBytesPerSecond(), TheNetwork->getOutgoingPacketsPerSecond());
			m_displayStrings[NetOutgoing]->setText( unibuffer );

			// Network performance stats
			unibuffer.format(u"Run Ahead: %d, Net FPS: %d, Packet arrival cushion: %d",
				TheNetwork->getRunAhead(), TheNetwork->getFrameRate(), TheNetwork->getPacketArrivalCushion());
			m_displayStrings[NetStats]->setText( unibuffer );

			// Client frame rate averages for all players in the game.  This only works right for the packet router.
			unibuffer.clear();
			Int numPlayers = TheNetwork->getNumPlayers();
			for (Int i = 0; i < numPlayers; ++i) {
				UnicodeString tempstr;
				tempstr.format(u"%s: %d ", TheNetwork->getPlayerName(i).str(), TheNetwork->getSlotAverageFPS(i));
				unibuffer.concat(tempstr);
			}
			m_displayStrings[NetFPSAverages]->setText( unibuffer );
		} else {
//			unibuffer.format(L"IN: 0.0 bytes/sec, 0.0 packets/sec");
//			m_displayStrings[NetIncoming]->setText( unibuffer );

			// Network outgoing bandwidth stats
//			unibuffer.format(L"OUT: 0.0 bytes/sec, 0.0 packets/sec");
//			m_displayStrings[NetOutgoing]->setText( unibuffer );
      unibuffer.format(u"");
//			unibuffer.format(L"Network not present");
			m_displayStrings[NetOutgoing]->setText(unibuffer);
			m_displayStrings[NetIncoming]->setText(unibuffer);
			m_displayStrings[NetStats]->setText(unibuffer);
			m_displayStrings[NetFPSAverages]->setText( unibuffer );
		}

		// selected object info stats
		unibuffer.format( u"Select Info: '%d' drawables selected", TheInGameUI->getSelectCount() );
		


		//Sorry, guys. I need a special kluge here to get constantdebug results for angry mob.
		//Do no be cross with me.
		//if there is not exactly one drawable selected it will report on the moused-over drawable
		if (TheInGameUI->getSelectCount() == 1)
			draw = TheInGameUI->getFirstSelectedDrawable();


		if( draw )
		{
			Object *obj = draw->getObject();
			AsciiString objectName;

			objectName.set( "No-Name" );
			if( obj && obj->getName().isEmpty() == FALSE )
				objectName = obj->getName();

			unibuffer.format( u"Select Info: '%S'(%S) at (%.3f,%.3f,%.3f)",
												draw->getTemplate()->getName().str(),
												objectName.str(),
												draw->getPosition()->x,
												draw->getPosition()->y,
												draw->getPosition()->z
											);

			const PhysicsBehavior *physics = obj->getPhysics();
			PhysicsTurningType turnType = physics ? physics->getTurning() : TURN_NONE;

			const DrawableLocoInfo *locoInfo = draw->getLocoInfo();
			if( locoInfo )
			{
				unibuffer2.format( u"\nPhysics Info -- Turn: %d, Pitch(accel): %.3f(%.3f), Roll(accel): %.3f(%.3f)",
													 turnType,
													 locoInfo->m_accelerationPitch, locoInfo->m_accelerationPitchRate,
													 locoInfo->m_accelerationRoll, locoInfo->m_accelerationRollRate );
				unibuffer.concat( unibuffer2 );
			}



		
			

			// (gth) compute some stats about the rendering cost of this drawable
#if defined(_DEBUG) || defined(_INTERNAL)	
			RenderCost rcost;
			for (DrawModule** dm = draw->getDrawModules(); *dm; ++dm)
			{
				(*dm)->getRenderCost(rcost);
			}
			if (rcost.getDrawCallCount() > 0) 
			{
				unibuffer2.format( u"\ndraw calls: %d(+%d) sort meshes: %d skins: %d  bones: %d",rcost.getDrawCallCount(),rcost.getShadowDrawCount(),rcost.getSortedMeshCount(),rcost.getSkinMeshCount(),rcost.getBoneCount());
				unibuffer.concat( unibuffer2 );
			}
#endif

			unibuffer.concat( u"\nModelStates: " );
			ModelConditionFlags mcFlags = draw->getModelConditionFlags();
			const int numEntriesPerLine = 4;
			int lineCount = 0;

			for( int i = 0; i < MODELCONDITION_COUNT; i++ )
			{
				if( mcFlags.test( i ) )
				{
					unibuffer2.format( u"%S ", ModelConditionFlags::getBitNames()[ i ] );
					unibuffer.concat( unibuffer2 );
					lineCount++;
					if( lineCount == numEntriesPerLine )
					{
						lineCount = 0;
						unibuffer.concat( u"\n" );
					}
				}
			}

			//Render ALL modelcondition statii

		}  // end if
		m_displayStrings[ SelectedInfo ]->setText( unibuffer );

	}

}

// W3DDisplay::drawDebugStats =================================================
/** Draw debug statistics */
//=============================================================================
void W3DDisplay::drawDebugStats( void )
{
	Int	x = 3;
	Int	y = 3;
	Color textColor = GameMakeColor( 255, 255, 255, 255 );
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );

	int linesOfStrings = DisplayStringCount;
#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_debugLinesToShow > -1) 
	{
		linesOfStrings = DX8Wrapper::stats.m_debugLinesToShow;
	}

#endif


	Int w, h;
	for (int i = 0; i < linesOfStrings; i++)
	{
		m_displayStrings[i]->draw( x, y, textColor, dropColor );
		m_displayStrings[i]->getSize(&w, &h);
		y += h;
	}

}  // end drawDebugStats

// W3DDisplay::drawFPSStats =================================================
/** Draw the FPS on the screen */
//=============================================================================
void W3DDisplay::drawFPSStats( void )
{
	Int	x = 3;
	Int	y = 20;
	Color textColor = GameMakeColor( 255, 255, 255, 255 );
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );

	int linesOfStrings = 1;

	for (int i = 0; i < linesOfStrings; i++)
	{
		m_benchmarkDisplayString->draw( x, y, textColor, dropColor );
	}
}


//=============================================================================
void StatDebugDisplay( DebugDisplayInterface *, void *, FILE *fp )
{
	DEBUG_CRASH(("This should never be called directly, but is just a placeholder for drawDebugStats()"));
}

// W3DDisplay::drawCurrentDebugDisplay =================================================
/** Draw current debug display */
//=============================================================================
void W3DDisplay::drawCurrentDebugDisplay( void )
{
	if (m_debugDisplayCallback == StatDebugDisplay)
	{
		drawDebugStats();
	}
	else
	{
		if ( m_debugDisplay && m_debugDisplayCallback )
		{
			m_debugDisplay->reset();
			// third parameter is the optional dump-to-file the stat dumper uses; on
			// screen there is no file, so NULL - Zero Hour grew the typedef and
			// never updated this one call.
			m_debugDisplayCallback( m_debugDisplay, m_debugDisplayUserData, NULL );
		}
	}
}  // end drawCurrentDebugDisplay

// W3DDisplay::calculateTerrainLOD =================================================
/** Calculates an adequately speedy terrain Level Of Detail. */
//=============================================================================
void W3DDisplay::calculateTerrainLOD( void )
{
	const Int NUM_SAMPLES=20;
	const Int NUM_TO_DISCARD=5;
	
	Int64 freq64 = getPerformanceCounterFrequency();

	char buf[_MAX_PATH];
	float frameTime = 0;
	float maxTimeLimit = TheGlobalData->m_terrainLODTargetTimeMS/1000.0f;
	TerrainLOD goodLOD = TERRAIN_LOD_MIN;
	TerrainLOD curLOD = TERRAIN_LOD_AUTOMATIC;
	Int count = 0;
#ifdef _DEBUG
	// just go to TERRAIN_LOD_NO_WATER, mirror off.
	TheWritableGlobalData->m_terrainLOD = TERRAIN_LOD_NO_WATER;
	m_3DScene->drawTerrainOnly(false);
	TheTerrainRenderObject->adjustTerrainLOD(0);
	return;
#endif
	do {
		Int i;
		float timeForFrame=0;
		frameTime = 0;
		switch(curLOD) {
			default: curLOD = TERRAIN_LOD_DISABLE; break;
			case TERRAIN_LOD_AUTOMATIC: curLOD = TERRAIN_LOD_MAX; break;
			case TERRAIN_LOD_MAX: curLOD = TERRAIN_LOD_NO_WATER; break;
			case TERRAIN_LOD_HALF_CLOUDS: curLOD = TERRAIN_LOD_DISABLE; break;
			case TERRAIN_LOD_NO_WATER: curLOD = TERRAIN_LOD_HALF_CLOUDS; break;
		}
		if (curLOD == TERRAIN_LOD_DISABLE) {
			break;
		}
		TheWritableGlobalData->m_terrainLOD = curLOD;
		m_3DScene->drawTerrainOnly(true);
		TheTerrainRenderObject->adjustTerrainLOD(0);
		for (i=0; i<NUM_SAMPLES; i++) {
			Int64 startTime64 = getPerformanceCounter();
			// start render block
			updateViews();
			if (WW3D::Begin_Render( true, true, Vector3( 0.0f, 0.0f, 0.0f ) ) == WW3D_ERROR_OK)
			{	// draw all views of the world
				drawViews();
				// render is all done!
				WW3D::End_Render();
			}
			Int64 time64 = getPerformanceCounter();
			timeForFrame = (float)((double)(time64-startTime64) / (double)(freq64));
			sprintf(buf, "%.2fms ", timeForFrame*1000.0f);
#if defined(_WIN32)
			::OutputDebugString(buf);
#else
			DEBUG_LOG(("%s", buf));
#endif
			if (i>=NUM_TO_DISCARD) {
				frameTime += timeForFrame;
				if (i>NUM_TO_DISCARD+1 && 
					(timeForFrame / ((i+1)-NUM_TO_DISCARD)) > 2*maxTimeLimit) {
					i++;
					break;
				}
			}
		}
		frameTime /= ((i)-NUM_TO_DISCARD);
		count++;
		sprintf(buf, "\n LOD %d, time %.2fms\n", curLOD, frameTime*1000.0f);
#if defined(_WIN32)
		::OutputDebugString(buf);
#else
		DEBUG_LOG(("%s", buf));
#endif
		if (frameTime<maxTimeLimit && goodLOD<curLOD) {
			goodLOD = curLOD;
		}
		if (frameTime < maxTimeLimit) break;
	} while (count<10);

	TheWritableGlobalData->m_terrainLOD = goodLOD;
	m_3DScene->drawTerrainOnly(false);
	TheTerrainRenderObject->adjustTerrainLOD(0);
#ifdef _DEBUG
	DEBUG_ASSERTCRASH(count<10, ("calculateTerrainLOD") );
#endif

}


Real W3DDisplay::getAverageFPS()
{
	return m_averageFPS;
}

Int W3DDisplay::getLastFrameDrawCalls()
{
	return Debug_Statistics::Get_Draw_Calls();
}

DECLARE_PERF_TIMER(BigAssRenderLoop)

// W3DDisplay::draw ===========================================================
/** Draw the entire W3D Display */
//=============================================================================
DECLARE_PERF_TIMER(W3DDisplay_draw)
static Bool s_screenShotPending = FALSE;	// F12 pressed: save the frame at the end of the next draw()
static void saveScreenShot(void);
static void captureVideoFrame(void);
static Bool videoRecordingFrame(void);

#ifdef DEBUG_LOGGING
//
// The frame rate watchdog in GameEngine.cpp reports the renderer as one number.  These split it:
// the world, and the interface drawn on top of it.  A slow frame is one or the other and they have
// nothing to do with each other.
//
extern Real TheSceneDrawMS;
extern Real TheUIDrawMS;
extern Real TheParticleUpdateMS;
extern Real TheOverlapWindowMS;
extern UnsignedInt TheSceneDrawCalls;

//=============================================================================
// R1, smooth motion (W3DSmoothMotion.h).  Three steps around the scene's render, and only the picture:
//   smoothMotionBegin    before updateViews: the blend's alpha, and on a new tick each drawable's position
//                        (the camera's lock follows the blended one)
//   smoothMotionApply    after the particles and the sync point, before the overlap window opens: on a new
//                        tick each model's transform is captured, then every model is shown blended
//   smoothMotionRestore  after the render loop: the logic transforms go back before picking and the logic
// A tick reads live bones (ParticleUplinkCannonUpdate), so it never runs beside a blend: a picture that holds
// one keeps its tick serial.  A picture with a tick beside it shows the state before that tick, which was due
// when it was handed over, so it is a whole tick behind and blends nothing anyway.  A picture drawn again
// beside it (phase 4) could only show that same state, since the next one is still being made, so while the
// present waits for the refresh the window closes instead (drawAgainBesideTick): the next pass's picture
// then shows, or blends toward, the new tick on the refresh the held copy would have taken.
//=============================================================================
bool TheSmoothMotionActive = false;
float TheSmoothMotionAlpha = 1.0f;
static UnsignedInt s_smoothPositionFrame = 0xFFFFFFFFu;
static UnsignedInt s_smoothModelFrame = 0xFFFFFFFFu;
static Bool s_smoothApplied = FALSE;
static Bool s_smoothBehind = FALSE;		// this picture is a whole tick or more behind: nothing captured or blended
static Bool s_pacingNoted = FALSE;			// ZH_SMOOTH_MOTION_STATS samples this pass's pictures, of s_pacingFrame
static UnsignedInt s_pacingFrame = 0;

/* Smooth motion's default: a blend only on a display that refreshes faster than the logic ticks.  A display
	 at the logic's rate or slower shows a new tick every refresh already, and the blend would only draw each
	 one a tick late.  The adapter's mode is asked once. */
static Int displayRefreshHz()
{
	static Int refresh = -1;
	if (refresh < 0)
	{
		D3DDISPLAYMODE mode;
		memset(&mode, 0, sizeof(mode));
		DX8Wrapper::_Get_D3D()->GetAdapterDisplayMode(WW3D::Get_Render_Device(), &mode);
		refresh = (Int)mode.RefreshRate;
		DEBUG_LOG(("smooth motion: the display refreshes at %d Hz, the logic ticks at %d: %s\n", refresh,
			LOGICFRAMES_PER_SECOND, refresh > LOGICFRAMES_PER_SECOND ? "models drawn between ticks" : "no blend"));
	}
	return refresh;
}

static Bool displayOutpacesLogic()
{
	return displayRefreshHz() > LOGICFRAMES_PER_SECOND;
}

/* With ZH_SMOOTH_MOTION_STATS, how evenly the picture's game time follows the wall clock: per window of 120
	 pictures, the spread of shown game time about the straight line through it against the wall clock, with
	 each tick's state held until the next (frame ticks) and blended (frame - 1 + fraction ticks).  A held
	 state on a faster screen spreads a tick over the square root of 12 (4.8 ms at 60 ticks a second, 9.6 at
	 30).  The line, and not
	 the wall clock itself, so a game the catch-up cap holds below full speed still measures; a gap over
	 100 ms (the load, a pause, a hitch) starts the window again. */
static void notePacing(UnsignedInt frame)
{
	const Int WINDOW = 120;
	const Int SHOWN = 2;
	// sums over the window, game time and wall time each counted from the window's start to keep them small
	static double wallStart, wallLast, x, xx, shownStart[SHOWN], y[SHOWN], yy[SHOWN], xy[SHOWN];
	static Int pictures = 0;
	const double tickMs = 1000.0 / (double)LOGICFRAMES_PER_SECOND;
	const double wallMs = (double)Clock_Ticks() * 1000.0 / (double)Clock_Ticks_Per_Second();
	const double shown[SHOWN] = { (double)frame * tickMs,
		((double)frame - 1.0 + (double)GameEngine_logicTickFraction()) * tickMs };
	if (pictures > 0 && wallMs - wallLast > 100.0)
		pictures = 0;
	wallLast = wallMs;
	if (pictures == 0)
	{
		wallStart = wallMs;
		x = xx = 0.0;
		for (Int i = 0; i < SHOWN; ++i)
			y[i] = yy[i] = xy[i] = 0.0;
	}
	const double w = wallMs - wallStart;
	x += w;
	xx += w * w;
	for (Int i = 0; i < SHOWN; ++i)
	{
		if (pictures == 0)
			shownStart[i] = shown[i];
		const double s = shown[i] - shownStart[i];
		y[i] += s;
		yy[i] += s * s;
		xy[i] += w * s;
	}
	if (++pictures < WINDOW)
		return;
	const double n = (double)WINDOW;
	const double sxx = xx - x * x / n;
	for (Int i = 0; i < SHOWN; ++i)
	{
		const double sxy = xy[i] - x * y[i] / n;
		const double syy = yy[i] - y[i] * y[i] / n;
		s_pacingSpread[i] += syy - sxy * sxy / sxx;
	}
	s_pacingPictures += WINDOW;
	pictures = 0;
}

static void smoothMotionBegin()
{
	// on a display faster than the logic, unless -nosmoothmotion says no, beside a tick or not;
	// -recordfps's pictures between two logic frames always blend, from the frame before the first so that
	// one is captured
	const Bool video = GameEngine_videoBlends();
	TheSmoothMotionActive = !TheGlobalData->m_headless
		&& ((TheGlobalData->m_smoothMotion && (TheGlobalData->m_smoothMotionAnyDisplay || displayOutpacesLogic()))
			|| video);
	TheSmoothMotionAlpha = TheSmoothMotionActive ? GameEngine_logicTickFraction() : 1.0f;
	// A picture a whole tick or more behind the battle shows every model at its logic transform, so it
	// captures and blends nothing, and a game that has fallen behind pays nothing for the blend.  The next
	// picture under a tick captures, late in its tick if need be (the transforms are still that tick's),
	// and a capture after a tick it missed snaps.  -recordfps pictures never skip: a frame's last one has
	// an alpha of 1, and the frame before the first blended one has to be captured.
	s_smoothBehind = TheSmoothMotionAlpha >= 1.0f && !video;
	static const Bool stats = getenv("ZH_SMOOTH_MOTION_STATS") != NULL;
	s_pacingNoted = stats && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isGamePaused();
	s_pacingFrame = TheGameClient->getFrame();
	if (s_pacingNoted)
		notePacing(s_pacingFrame);
	if (!TheSmoothMotionActive || s_smoothBehind)
		return;
	const UnsignedInt frame = TheGameClient->getFrame();
	if (frame == s_smoothPositionFrame)
		return;
	const Int64 passStart = Clock_Ticks();
	s_smoothPositionFrame = frame;
	TheGameClient->walkDrawablesInJobs(GameClient::WALK_PLACES, [](Drawable *draw, void *clientFrame) -> Bool
	{
		draw->smoothMotionCapturePosition(*static_cast<const UnsignedInt *>(clientFrame));
		return TRUE;
	}, const_cast<UnsignedInt *>(&frame));
	s_smoothPassTicks += Clock_Ticks() - passStart;
}

static void smoothMotionApply()
{
	if (!TheSmoothMotionActive)
		return;
	++s_smoothPasses;
	if (s_smoothBehind)
		return;
	const Int64 passStart = Clock_Ticks();
	const UnsignedInt frame = TheGameClient->getFrame();
	const Bool newTick = frame != s_smoothModelFrame;
	s_smoothModelFrame = frame;
	for (Drawable *draw = TheGameClient->firstDrawable(); draw != NULL; draw = draw->getNextDrawable())
	{
		TheGameClient->prefetchDrawablesAfter(draw, GameClient::WALK_DRAWABLES);
		DrawModule **modules = draw->getDrawModules();
		if (modules == NULL)
			continue;
		if (newTick)
		{
			const Bool marked = draw->isMotionDiscontinuous();
			for (DrawModule **dm = modules; *dm; ++dm)
				(*dm)->smoothMotionCapture(frame, marked);
			draw->clearMotionDiscontinuity();
			// The armed control of R1's proof, and nothing else: ZH_R1_LEAK=1 writes the blended position back
			// into the Object - exactly what smooth motion must never do - so a run with it has to end on a
			// different CRC than one without.  Never set outside that test.
			static const Bool leak = getenv("ZH_R1_LEAK") != NULL;
			Coord3D shown;
			if (leak && draw->getObject() != NULL && draw->getSmoothMotionPosition(0.5f, &shown))
				draw->getObject()->setPosition(&shown);
		}
		for (DrawModule **dm = modules; *dm; ++dm)
			(*dm)->smoothMotionApply(TheSmoothMotionAlpha);
		// With ZH_SMOOTH_MOTION_STATS, how far an aircraft's logic position - where its exhaust and its health
		// bar are, which stay on the ticks - leads the place it is drawn (a question about fast units).
		static const Bool stats = getenv("ZH_SMOOTH_MOTION_STATS") != NULL;
		Coord3D shown;
		if (stats && draw->getObject() != NULL && draw->getObject()->isKindOf(KINDOF_AIRCRAFT)
			&& draw->getSmoothMotionPosition(TheSmoothMotionAlpha, &shown))
		{
			const Coord3D *logic = draw->getPosition();
			const Real dx = logic->x - shown.x, dy = logic->y - shown.y, dz = logic->z - shown.z;
			const Real lead = sqrtf(dx * dx + dy * dy + dz * dz);
			s_aircraftLeadSum += lead;
			++s_aircraftLeadCount;
			if (lead > s_aircraftLeadMax)
				s_aircraftLeadMax = lead;
			const Real radius = draw->getObject()->getGeometryInfo().getBoundingSphereRadius();
			if (radius > s_aircraftRadiusMax)
				s_aircraftRadiusMax = radius;
		}
	}
	s_smoothApplied = TRUE;
	s_smoothPassTicks += Clock_Ticks() - passStart;
}

/* Phase 4's picture drawn again beside the tick.  Only a pass with no blend held hands its tick over, so
	 this picture, like the pass's first, is a whole tick behind and shows the logic transforms; it touches
	 no drawable and no logic, and is only counted, for the cost and pacing figures. */
static void smoothMotionDrawAgain()
{
	DEBUG_ASSERTCRASH(!s_smoothApplied, ("smooth motion: a blend held beside a tick"));
	if (s_pacingNoted)
		notePacing(s_pacingFrame);
	if (TheSmoothMotionActive)
		++s_smoothPasses;
}

/* Phase 4 asks whether to draw again while the tick runs on.  A picture drawn again holds the last tick's
	 state, and with a present that waits for the refresh it holds it for a whole refresh, whatever its own
	 length: the tick ends inside that refresh and its state waits for the next one, so with Smooth Motion
	 off a vsynced screen showed one state a refresh too long and the next a refresh late.  With the blend
	 on, the pass after the tick would show a state between the last two ticks instead.  Either way the
	 window closes and waits for the tick.  With the blend off only while the last tick fitted in a
	 refresh: a longer tick (a slow one, or 144 Hz and up) misses that refresh anyway, and the held copy
	 gives it a fresh camera where waiting repeated the old picture and the scroll juddered at the tick's
	 cadence.  Without vsync the held copy costs no refresh of its own and is still drawn. */
static Bool drawAgainBesideTick( LogicThread::OverlapWindow &window, Real pictureMS )
{
#if defined(_WIN32)
	const Bool presentWaitsForRefresh = TheGlobalData->m_vsync;
#else
	const Bool presentWaitsForRefresh = TRUE;	// the SDL GPU swapchain's VSYNC, whatever was asked for
#endif
	Bool tickFitsRefresh = TheSmoothMotionActive;
	if (!tickFitsRefresh && presentWaitsForRefresh)
	{
		Real tickMS = 0.0f, waitMS = 0.0f;
		LogicThread::takeOverlapTimes(tickMS, waitMS);	// a read: the last overlapped tick's length
		const Int refresh = displayRefreshHz();
		tickFitsRefresh = tickMS <= 1000.0f / (Real)(refresh > 0 ? refresh : 60);
	}
	if (presentWaitsForRefresh && tickFitsRefresh && !GameEngine_videoBlends())
	{
		window.close();
		return FALSE;
	}
	return window.closeOrDrawAgain( pictureMS );
}

static void smoothMotionRestore()
{
	if (!s_smoothApplied)
		return;
	s_smoothApplied = FALSE;
	const Int64 passStart = Clock_Ticks();
	for (Drawable *draw = TheGameClient->firstDrawable(); draw != NULL; draw = draw->getNextDrawable())
	{
		DrawModule **modules = draw->getDrawModules();
		if (modules == NULL)
			continue;
		for (DrawModule **dm = modules; *dm; ++dm)
			(*dm)->smoothMotionRestore();
	}
	s_smoothPassTicks += Clock_Ticks() - passStart;
}

static Real w3dElapsedMS( const Int64 &from, const Int64 &to )
{
	Int64 freq;
	freq = Clock_Ticks_Per_Second();
	if( freq < 1 )
		return 0.0f;
	return (Real)((double)(to - from) * 1000.0 / (double)freq);
}
#endif

/* Whether this pass draws a picture.  TiVO's fast forward through a replay draws one logic frame a
	 second of game time. */
static Bool rendersThisPass( void )
{
#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	return (TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND == 1) || ( ! ( !TheGameLogic->isGamePaused() && TheGlobalData->m_TiVOFastMode) );
#else
	return (TheGameLogic->getFrame() % LOGICFRAMES_PER_SECOND == 1) || ( ! (!TheGameLogic->isGamePaused() && TheGlobalData->m_TiVOFastMode && TheGameLogic->isInReplayGame()) );
#endif
}

/* LOGIC-THREAD.md phase 3.  The sync point of the render: everything the render below reads of logic
	 is taken here, before the overlap window opens, and the render reads only these.  The logic frame,
	 the overlays that ask objects what to show, recorded for the render to replay, the particles'
	 stealth fades and fields, the toppling trees, and the strings the last pass's overlays freed, now
	 that nothing recorded draws them.  The scene's own reads of an object were taken by
	 GameClient::update's drawable walk (Drawable::getObjectForDraw) and the radar's blips by its update. */
extern void W3DControlBar_takeReadsForRender( void );

/// GameClient::walkDrawablesInJobs' work: the look of a drawable that has only fields to copy
static Bool takeOwnLook( Drawable *draw, void * )
{
	if( !draw->isLookItsOwn() )
		return FALSE;
	draw->takeLookForDraw();
	return TRUE;
}

static void takeReadsForRender( Bool renders )
{
	TheDisplay->freeDeferred();
	TheGameLogic->takeFrameForDraw();
	// step 3b: what the tick handed over at the window's opening writes beside the render, the client's
	// clock, each drawable's look (after the views' update eased its fades) and the players the control
	// bar's painters ask
	TheGameClient->takeFrameForDraw();
	Drawable_flashOrderTargets();		// before the looks are taken, so a flash shows in this picture
	Drawable::takeStealthClock();		// the stealth fades' clock, once for every look below
	const std::vector<DrawableID> &unlookedDrawables = TheGameClient->walkDrawablesInJobs( GameClient::WALK_DRAWABLES, takeOwnLook, NULL );
	for( size_t unlooked = 0; unlooked < unlookedDrawables.size(); ++unlooked )
	{
		Drawable *draw = TheGameClient->findDrawableByID( unlookedDrawables[ unlooked ] );
		// flushes the conditions the client set; inside the window the scene's dirty walk is a no-op
		draw->getDrawModules();
		draw->takeLookForDraw();
	}
	W3DControlBar_takeReadsForRender();
	W3DFractureDraw::takeReadsForRender();		// a repaired structure's health, before the fragments step
	if( !renders || TheGlobalData->m_breakTheMovie || TheGlobalData->m_disableRender )
		return;
	// the mobs' members for their health bars and selection rings, at the positions they are shown
	Drawable_takeMobsForRender( TheSmoothMotionActive && TheSmoothMotionAlpha < 1.0f, TheSmoothMotionAlpha );
	for( View *view = TheDisplay->getFirstView(); view; view = TheDisplay->getNextView( view ) )
		static_cast<W3DView *>( view )->recordPostDraw();
	TheInGameUI->recordDraw();
	TheTerrainRenderObject->takeWaypointsForRender();
	// never the load screen's: no tick runs beside it, and with the shroud off nothing wipes what it would
	// read before the partition's first update
	if( !TheGlobalData->m_loadScreenRender )
		TheTerrainRenderObject->takePropShroudForRender();
	TheTerrainRenderObject->stepTrees();	// before the particles: a falling tree's FX makes systems
#if ZH_MODERN_WATER
	if (TheWaterRenderObj) TheWaterRenderObj->takeReadsForRender();
#endif
	static_cast<W3DParticleSystemManager *>( TheParticleSystemManager )->takeReadsForRender();
}

CinematicAnimationClockMode CinematicCameraModeForClientUpdate()
{
	CinematicAnimationClockMode mode;
	if (!TheGameLogic || !TheGlobalData) return mode;
	mode.singlePlayer = TheGameLogic->isInGame() && TheGameLogic->isInSinglePlayerGame();
	mode.network = TheNetwork != NULL || TheGameLogic->isInMultiplayerGame();
	mode.replay = TheGameLogic->isInReplayGame()
		|| (TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_PLAYBACK);
	mode.headless = TheGlobalData->m_headless;
	mode.shell = TheGameLogic->isInShellGame();
	mode.loading = TheGlobalData->m_loadScreenRender || TheGameLogic->isLoadingMap()
		|| TheGameLogic->isLoadingSave() || TheGameLogic->isClearingGameData();
	mode.fast = TheGlobalData->m_turbo || (TheScriptEngine && TheScriptEngine->isTimeFast());
	mode.video = TheGlobalData->m_videoEndFrame > 0 || GameEngine_isVideoFrame();
	mode.capture = TheGlobalData->m_screenShotFrame > 0 || s_screenShotPending;
	mode.pictureClock = GameEngine_videoPictures() > 1;
	return mode;
}

void W3DDisplay::draw( void )
{
	USE_PERF_TIMER(W3DDisplay_draw)
	static UnsignedInt syncTime = 0;

	// the load screen and the end-of-load fade draw from inside the map-load tick, outside the engine's
	// client scope: a height asked of a logic object here is measured, never stored (Thing::CachePeek)
	Thing::CachePeek drawReadsLeaveNoCache;

	extern RenderWindow ApplicationHWnd;	// WinMain's HWND on Windows
#if defined(_WIN32)	// off Windows a minimised window is C2's to report
	if (ApplicationHWnd && ::IsIconic(ApplicationHWnd)) {
		// A network game keeps its logic running while minimized (Win32GameEngine::update), and
		// the particle update below is the only thing that retires a particle system, so skipping
		// it with the draw stacked up every system the match made in the meantime, all of them to
		// start emitting at once on return (TheSuperHackers #2709 reproduce it with Propaganda
		// Towers).  Same bookkeeping as the lost-device branch below, and the light pulses' with it.
		TheParticleSystemManager->update();
		stepDynamicLights();
		return;
	}
#endif

	// -nodevice: there is no device to begin a scene on.  The load screen asks for a draw of its
	// own while a map loads, so this is reached before the first frame and not only from the loop.
	if (TheGlobalData && TheGlobalData->m_noRenderDevice) {
		return;
	}

	followTextureFilter();
	// The load screen draws its interface into the scene target, and the black and white view, the
	// motion blur and the cross fade draw the world into a texture the screen's size whose depth no
	// soft particle, water or hazard cloud reads: all of them keep the screen's size.
	const Int viewFilter = TheTacticalView ? (Int)TheTacticalView->getViewFilterType() : (Int)FT_NULL_FILTER;
	const Bool worldIntoFilter = viewFilter == FT_VIEW_BW_FILTER || viewFilter == FT_VIEW_MOTION_BLUR_FILTER
		|| viewFilter == FT_VIEW_CROSSFADE;
	Direct3D11_Set_Render_Scale( ( TheGlobalData->m_loadScreenRender || worldIntoFilter )
		? 100 : (unsigned)TheGlobalData->m_renderScale );

	updateAverageFPS();
	if (TheGlobalData->isDynamicLODEnabled() && TheGameLogic->getShowDynamicLOD())
	{
		DynamicGameLODLevel lod=TheGameLODManager->findDynamicLODLevel(m_averageFPS);
		TheGameLODManager->setDynamicLODLevel(lod);
	}
	else
	{	//if dynamic LOD is turned off, force highest LOD
		TheGameLODManager->setDynamicLODLevel(DYNAMIC_GAME_LOD_VERY_HIGH);
	}

	if (TheGlobalData->m_terrainLOD == TERRAIN_LOD_AUTOMATIC && TheTerrainRenderObject) 
	{
		calculateTerrainLOD();
	}
#ifdef EXTENDED_STATS
AGAIN:
#endif

#ifdef DUMP_PERF_STATS
	if( TheGlobalData->m_dumpPerformanceStatistics )
	{
		TheStatDump.dumpStats( FALSE, TRUE );
		TheWritableGlobalData->m_dumpPerformanceStatistics = FALSE;
	}
  //The <= GAME_REPLAY essentially means, GAME_SINGLE_PLAYER || GAME_LAN || GAME_SKIRMISH || GAME_REPLAY
  else if ( TheGlobalData->m_dumpStatsAtInterval && TheGameLogic->getGameMode() <= GAME_REPLAY )
  {
    Int interval = TheGlobalData->m_statsInterval;
    if ( TheGameLogic->getFrame() > 0 && (TheGameLogic->getFrame() % interval) == 0 )
    {
  	  TheStatDump.dumpStats( TRUE, TRUE );
    	TheInGameUI->message( UnicodeString( u"-stats is running, at interval: %d." ), TheGlobalData->m_statsInterval );
    }
  }




#endif

	// compute debug statistics for display later
	if ( m_debugDisplayCallback == StatDebugDisplay 
#if defined(_DEBUG) || defined(_INTERNAL)
				|| TheGlobalData->m_benchmarkTimer > 0
#endif
			)
	{
		gatherDebugStats();
	}
#ifdef EXTENDED_STATS
	else 
	{
		DX8Wrapper::stats.m_showingStats = false;
	}
#endif

#ifdef SAMPLE_DYNAMIC_LIGHT
	Vector3 loc;
	loc = theDynamicLight->Get_Position();
	loc.X += theLightXOffset;
	if(loc.X>128) theLightXOffset = -theLightXOffset;
	if(loc.X<0) theLightXOffset = -theLightXOffset;
	loc.Y += theLightYOffset;
	if(loc.Y>128) theLightYOffset = -theLightYOffset;
	if(loc.Y<0) theLightYOffset = -theLightYOffset;
	theDynamicLight->Set_Position(loc);
#endif


	/// @todo Make more explicit drawing layers(ground, ground UI, objects, object UI, overlay UI)

	///@todo: Ask Vegas why the LOD optimizer hangs particle system.
 	//
  	// Predictive LOD optimizer optimizes the mesh LOD levels to match 
  	// the given polygon budget
  	//
	//PredictiveLODOptimizerClass::Optimize_LODs( 5000 );

	// Only a scripted frozen-time camera pan may hold us inside the render do-loop
	// below. The "client outran logic" case (lastFrame == getFrame()) must NOT: with
	// rendering decoupled from the logic tick that is the common case, and looping on
	// it kept draw() spinning - message pump dead - until the shell map's camera
	// movement of the moment finished.
	Bool loopForCameraMovement = TheTacticalView->isTimeFrozen() && !TheTacticalView->isCameraMovementFinished()
		&& !TheScriptEngine->isTimeFrozenDebug() && !TheScriptEngine->isTimeFrozenScript()
		&& !TheGameLogic->isGamePaused();

	Bool freezeTime = TheTacticalView->isTimeFrozen() && !TheTacticalView->isCameraMovementFinished();
	freezeTime = freezeTime || TheScriptEngine->isTimeFrozenDebug() || TheScriptEngine->isTimeFrozenScript();
	freezeTime = freezeTime || TheGameLogic->isGamePaused();

	// hack to let client spin fast in network games but still do effects at the same pace. -MDC
	// A -recordfps picture is a step of its own: the clock moves on each picture of a logic frame and
	// stands still on a pane's second draw of one
	static UnsignedInt lastFrame = ~0;
	const UnsignedInt picture = TheGameClient->getFrame() * GameEngine_videoPictures() + GameEngine_videoPicture();
	// Snapshot before opening the logic/render overlap. A normal repeated picture can
	// advance its animation clock with the moving camera; real freezes and diagnostic
	// recording/replay sessions retain their existing duplicate rule.
	const CinematicAnimationClockMode animationClockMode = CinematicCameraModeForClientUpdate();
	freezeTime = CinematicAnimationClockFrozen(freezeTime, lastFrame == picture, animationClockMode);
	lastFrame = picture;

	/// @todo: I'm assuming the first view is our main 3D view.
	W3DView *primaryW3DView=(W3DView *)getFirstView();
	if (!freezeTime && TheScriptEngine->isTimeFast())
	{
		// the scripted camera moves step once a retail frame, as everywhere else
		static UnsignedInt lastCameraRetailFrame = ~0u;
		const UnsignedInt cameraRetailFrame = TheGameClient->getFrame() / LOGICFRAMES_PER_RETAIL_FRAME;
		if (cameraRetailFrame != lastCameraRetailFrame)
		{
			lastCameraRetailFrame = cameraRetailFrame;
			// a retail frame of game time is GAME_SPEED_PERCENT / 100 steps, the script's timers' clock
			static Int cameraStepHundredths = 0;
			cameraStepHundredths += GAME_SPEED_PERCENT;
			while (cameraStepHundredths >= 100)
			{
				cameraStepHundredths -= 100;
				primaryW3DView->updateCameraMovements();  // Update camera motion effects.
			}
		}
		// a tick's length is no whole number of milliseconds at every rate (33.3 at 30), so the remainder
		// is carried rather than dropped
		static Real fastRemainderMs = 0.0f;
		fastRemainderMs += TheW3DFrameLengthInMsec * ( (Real)GAME_SPEED_PERCENT / 100.0f );	// a tick of game time, as below
		const UnsignedInt fastStepMs = (UnsignedInt)fastRemainderMs;
		fastRemainderMs -= (Real)fastStepMs;
		syncTime += fastStepMs;
		// the camera was stepped here, outside W3DView::update: its scripted clock must not pay this time again
		W3DView::resyncScriptedClock();
		return;
	}

	Debug_Statistics::Begin_Statistics();	//reset all counters (polygons, vertices, etc) before drawing

	//update state of all the terrain tracks (fade, remove, etc.)
	/// @todo: Is there a better place to put per-frame updates like this?

	if(TheGlobalData->m_loadScreenRender != TRUE)
	{

		if (TheTerrainTracksRenderObjClassSystem)
			TheTerrainTracksRenderObjClassSystem->update();

		//Shroud data is needed to render all other views, so handle this first.
		if (TheTerrainRenderObject)
		{	
			//update the shroud surface here since it may be needed by reflections
			if (TheTerrainRenderObject->getMap())	//make sure a valid map is loaded into terrain.
			{
				if (TheTerrainRenderObject->getShroud())
				{
					TheTerrainRenderObject->getShroud()->render(primaryW3DView->get3DCamera());
				}
			}
		}
	}

	if (!freezeTime)
	{
		//
		// This is W3D's clock: every skeletal animation, texture flipbook and W3D-driven effect
		// reads its time from it. EA advanced it a constant TheW3DFrameLengthInMsec per rendered
		// frame - the @todo below - which is only the right answer while the renderer is pinned to
		// 30fps. It is not any more, so advance it by the real time that has actually passed and
		// the animations keep their authored speed at whatever frame rate the machine manages.
		//
		static UnsignedInt prevSyncMs = 0;
		const UnsignedInt nowSyncMs = Clock_Milliseconds();
		if (prevSyncMs == 0)
			prevSyncMs = nowSyncMs;

		UnsignedInt deltaMs = nowSyncMs - prevSyncMs;
		prevSyncMs = nowSyncMs;
		// a level load must not fast-forward everything; four retail frames, as it was at 30
		const UnsignedInt MAX_SYNC_STEP_MS = 4 * MSEC_PER_SECOND / RETAIL_LOGICFRAMES_PER_SECOND;
		if (deltaMs > MAX_SYNC_STEP_MS)
			deltaMs = MAX_SYNC_STEP_MS;
		// the pacer's rate over the native tick moves the animations with it both ways: a cinematic that
		// slowed the game slows them, or soldiers march on the spot, and a game or replay played faster
		// than native (200 percent, a replay's speed keys) speeds them up, or they skate.  The step is
		// capped again after the scaling, so one hitch at a high rate cannot jump the clock
		const Real missionRate = GameEngine_missionTimeRate();
		if (missionRate != 1.0f)
		{
			static Real slowedMs = 0.0f;
			slowedMs += deltaMs * missionRate;
			deltaMs = (UnsignedInt)slowedMs;
			slowedMs -= deltaMs;
			if (deltaMs > MAX_SYNC_STEP_MS)
				deltaMs = MAX_SYNC_STEP_MS;
		}
		// a recorded picture is its share of a logic frame however long it took to draw and save, so the
		// clock moves that much too, or the footage plays every animation fast.  Read off the pictures'
		// own clock rather than added up: a logic frame is not always a whole number of milliseconds, and
		// a tick length cut to whole milliseconds (16 at 60) played the footage 4% slow
		if (videoRecordingFrame())
		{
			static UnsignedInt prevPictureMs = 0;
			const UnsignedInt pictureMs = GameEngine_pictureMilliseconds();
			deltaMs = pictureMs - prevPictureMs;
			if (pictureMs < prevPictureMs || deltaMs > MAX_SYNC_STEP_MS)
				deltaMs = (UnsignedInt)( TheW3DFrameLengthInMsec / (Real)GameEngine_videoPictures() );	// the first recorded picture
			prevPictureMs = pictureMs;
		}
		// the game speed: a unit covers GAME_SPEED_PERCENT of a wall second's game time each wall second,
		// so its walk cycle, every flipbook and every W3D effect runs that much faster too, or soldiers skate.
		// The animation durations set from logic frames are game milliseconds for the same reason
		if (GAME_SPEED_PERCENT != 100)
		{
			static Real spedMs = 0.0f;
			spedMs += deltaMs * ( (Real)GAME_SPEED_PERCENT / 100.0f );
			deltaMs = (UnsignedInt)spedMs;
			spedMs -= deltaMs;
		}

		syncTime += deltaMs;
		// allow W3D to update its internals
		//	WW3D::Sync( GetTickCount() );
	}
	WW3D::Sync( syncTime );

	// Fast & Frozen time limits the time to 33 fps.
	Int minTime = 30;
	static Int prevTime = Clock_Milliseconds(), now;

	now=Clock_Milliseconds();
	if (TheTacticalView->getTimeMultiplier()>1) 
	{
		static Int timeMultiplierCounter = 1;
		timeMultiplierCounter--;
		if (timeMultiplierCounter>1) 
			return;
		timeMultiplierCounter = TheTacticalView->getTimeMultiplier();
		// limit the framerate, because while fast time is on, the game logic is running as fast as it can.
	}	
	else 
	{
		now = Clock_Milliseconds();
		prevTime = now - minTime;		 // do the first frame immediately.
	} 


	// the span a logic thread could run beside, marked for LOGIC-THREAD.md phase 3's count of logic reads
	// made inside it; opened each time round below and closed after End_Render, or after the loop when
	// a continue skips that.  Phase 4: while the tick handed over at its opening runs on and another
	// picture fits before the next tick is due, it stays open and the loop draws the same state again
	LogicThread::OverlapWindow overlapWindow;
	Bool drawAgain = FALSE;
	do {
		Int64 pictureStart = Clock_Ticks();	// phase 4 weighs the next picture by this one, sync point left out
#ifdef DEBUG_LOGGING
		Int64 tOverlapStart = 0;		// the part a logic thread could run beside, TheOverlapWindowMS
#endif

		{
			if(TheGlobalData->m_loadScreenRender != TRUE)
			{
			
				//
				// The frame rate is no longer capped: this used to hold every frame to 33fps
				// whenever m_useFpsLimit was set, which is any game started from the menus, and
				// everything that rode on the render rate has been put on a clock of its own
				// instead. The scripted-camera loop below is the exception - it advances the
				// camera one step per iteration and has no clock, so a cinematic pan would run
				// through in a few milliseconds. That one still gets paced.
				//
				while(loopForCameraMovement && (now - prevTime) < minTime-1)
				{
					sleepMilliseconds(1);	// ::Sleep on Windows; was a pure spin; this loop can run for whole camera pans
					now = Clock_Milliseconds();
				}
				prevTime = now;
			}
		}

		// update all views of the world - recomputes data which will affect drawing
		if (DX8Wrapper::_Get_D3D_Device() && (DX8Wrapper::_Get_D3D_Device()->TestCooperativeLevel()) == D3D_OK)
		{	//Checking if we have the device before updating views because the heightmap crashes otherwise while
			//trying to refresh the visible terrain geometry.
			if (drawAgain)
			{
				// Phase 4: the last tick's state again, with only the scroll the input holds applied to the
				// camera.  No view update, particle update or sync point, which read logic, and W3D's clock
				// stands still, so nothing that steps on the frame time steps twice
				WW3D::Sync( syncTime );
				now = Clock_Milliseconds();		// the letterbox's fade runs on it
				TheLookAtTranslator->scrollView();
				primaryW3DView->updateCameraBesideTick();
				smoothMotionDrawAgain();
#ifdef DEBUG_LOGGING
				tOverlapStart = Clock_Ticks();
#endif
			}
			else
			{
				const Int64 tViewStart = Clock_Ticks();
				smoothMotionBegin();
//				if(TheGlobalData->m_loadScreenRender != TRUE)
					updateViews();
				GameEngine_notePark( PARK_VIEW, tViewStart );

				// a draw from inside a tick (the load screen the map start paints) is the tick's own.  The
				// tick runs beside a render that reads logic only through the sync point's copies, which
				// rules out the scripted camera's loop of renders, the debug overlays and displays that walk
				// the objects live, -cinema's own interface, a blend on the models (the tick reads live
				// bones; smoothMotionApply below makes one exactly when this holds) and the load screen.
				const Bool blends = TheSmoothMotionActive && !s_smoothBehind;
				Bool mayOverlap = !loopForCameraMovement && rendersThisPass() && !blends
					&& m_debugDisplayCallback == NULL && !TheGlobalData->m_loadScreenRender
					&& !TheGlobalData->m_breakTheMovie && !TheGlobalData->m_disableRender	// takeReadsForRender took nothing
					&& !TheGlobalData->m_showLanes && !CinemaDirector_hidesHud()
					&& !TheObserverCamera.isWindowDrawn();
#if defined(_DEBUG) || defined(_INTERNAL)
				mayOverlap = mayOverlap && !TheGlobalData->m_debugAI && !TheGlobalData->m_debugCamera
					&& !TheGlobalData->m_showAudioLocations;
#else
				mayOverlap = mayOverlap && !TheGlobalData->m_debugAI;
#endif
				// LOGIC-THREAD.md 7.4: a window that may carry a tick runs the particle update inside it,
				// beside the tick, on what takeReadsForRender took for it.  Everywhere else it runs here.
				const Bool opensWindow = !TheGameLogic->isInGameLogicUpdate();
				const Bool particlesInWindow = opensWindow && mayOverlap;
				Int64 tParticleStart = 0, tParticleEnd = 0;
				if( !particlesInWindow )
				{
					tParticleStart = Clock_Ticks();
					TheParticleSystemManager->update();//LORENZEN AND WILCZYNSKI MOVED THIS FROM ITS NATIVE POSITION, ABOVE
	                                           //FOR THE PURPOSE OF LETTING THE PARTICLE SYSTEM LOOK UP THE RENDER OBJECT"S
	                                           //TRANSFORM MATRIX, WHILE IT IS STILL VALID (HAVING DONE ITS CLIENT TRANSFORMS
	                                           //BUT NOT YET RESETTING TOT HE LOGICAL TRANSFORM)
	                                           //THE RESULT IS THAT PARTICLESYSTEMS LINKED TO BONES IN DRAWABLES.OBJECTS
	                                           //MOVE WITH THE CLIENT TRANSFORMS, NOW.
	                                           //REVOLUTIONARY!
	                                           //-LORENZEN
					tParticleEnd = Clock_Ticks();
					GameEngine_notePark( PARK_PARTICLES, tParticleStart );
#ifdef DEBUG_LOGGING
					TheParticleUpdateMS = w3dElapsedMS( tParticleStart, tParticleEnd );
#endif
				}
				const Int64 tReadsStart = Clock_Ticks();
				takeReadsForRender( rendersThisPass() );
				// R1: after the particles read the logic bones (Lorenzen's note above) and the sync point
				// flushed the models' conditions, before anything renders and before a tick may start
				smoothMotionApply();
				GameEngine_notePark( PARK_READS, tReadsStart );
#ifdef DEBUG_LOGGING
				tOverlapStart = Clock_Ticks();
#endif
				// held from before the opening, so the tick it wakes finds no system until the update is done
				std::unique_lock<std::recursive_mutex> particleHold;
				if( particlesInWindow )
					particleHold = TheParticleSystemManager->holdForWindowUpdate();
				if( opensWindow )
					overlapWindow.open( mayOverlap );
				if( particlesInWindow )
				{
					// no model is blended (mayOverlap), so the bones it reads are the logic ones, as above
					tParticleStart = Clock_Ticks();
					TheParticleSystemManager->update();
					particleHold.unlock();
					tParticleEnd = Clock_Ticks();
#ifdef DEBUG_LOGGING
					TheParticleUpdateMS = w3dElapsedMS( tParticleStart, tParticleEnd );
#endif
				}
				pictureStart = Clock_Ticks();
			}

			// After the smooth motion, so a lamp's light sits where its model is drawn this frame.
			if (primaryW3DView && primaryW3DView->get3DCamera())
				W3DModelDraw::lightHeadlights(primaryW3DView->get3DCamera()->Get_Position());

			// A fractured structure's fall and dust, seen or not, before any view draws it.
			W3DFractureDraw::updateAll();

			// The Reforged machine gun rounds and their smoke, seen or not, on every picture.
			W3DTracerDraw::flyAll();

			// Once a frame and before any view draws, so a script's blur or black and white filter
			// does not cost the haze its levels and shroud the way pushing it from the default filter did.
			if (isUnitStageOpen())
				W3DShaderManager::clearProtoHaze();		// no view draws, so nothing for the shell map either
			else
			{
				W3DShaderManager::pushProtoHaze();

				if (TheWaterRenderObj)
					TheWaterRenderObj->updateRenderTargetTextures(primaryW3DView->get3DCamera());	//do a render into each texture

				//Can't render into textures while rendering to screen so these textures need to be updated
				//before we enter main rendering loop.
				if (TheW3DProjectedShadowManager)
					TheW3DProjectedShadowManager->updateRenderTargetTextures();
			}
		}
		else
		{
			//
			// The particle manager's update is bookkeeping, not drawing: it ages particles, retires
			// the systems that have finished and frees them.  Skipping it along with the rendering
			// meant that for as long as the device was gone the game went on creating particle
			// systems and destroyed none.  Locking the Windows session is the reliable way to see
			// it - a hundred rocket buggies firing at the ground push that list into six figures in
			// under a minute, every walk of it gets slower as it grows, and what you unlock to is a
			// game that has either run out of memory or stopped responding.
			//
			// Above it runs right after updateViews on purpose (see Lorenzen's note), so the systems
			// read the client transform while it is still valid.  There is no updateViews here and
			// nothing to draw the result of, so a frame's worth of stale transforms costs nothing.
			// Not beside a tick (phase 4's pictures drawn again), which may be making systems.
			// The light pulses fade and park only in the render as well (RTS3DScene::stepDynamicLights).
			//
			if (!drawAgain)
				TheParticleSystemManager->update();
			stepDynamicLights();
		}

		Debug_Statistics::End_Statistics();	//record number of polygons rendered in RenderTargetTextures.

		//Store number of polygons rendered in renderTargetTextures.
		Int numRenderTargetPolygons=Debug_Statistics::Get_DX8_Polygons();
		Int numRenderTargetVertices=Debug_Statistics::Get_DX8_Vertices();

		// start render block
		if ( rendersThisPass() )
		{
			USE_PERF_TIMER(BigAssRenderLoop)
			static Bool couldRender = true;
			if ((TheGlobalData->m_breakTheMovie == FALSE) && (TheGlobalData->m_disableRender == false) && WW3D::Begin_Render( true, true, Vector3( 0.0f, 0.0f, 0.0f ), TheWaterTransparency->m_minWaterOpacity ) == WW3D_ERROR_OK)		
			{
				
				if(TheGlobalData->m_loadScreenRender == TRUE)
				{	
					TheInGameUI->draw();
					if( TheMouse )
						TheMouse->draw();	//keep applying the current cursor style so it remains hidden if needed.
					// the load screen's frames end here, and the console has to draw over them too
					if( TheGameConsole )
						TheGameConsole->render();
					// F12 photographs the load screen as it does the match
					if( s_screenShotPending )
					{
						s_screenShotPending = FALSE;
						saveScreenShot();
					}
					WW3D::End_Render();
					overlapWindow.close();
					drawAgain = FALSE;
					continue;
				}
				couldRender = true;
				W3DShaderManager::beginMainPostScene();
				// add the number of verts/polygons drawn before the main scene
				if (numRenderTargetPolygons || numRenderTargetVertices)
					Debug_Statistics::Record_DX8_Polys_And_Vertices(numRenderTargetPolygons,numRenderTargetVertices,ShaderClass::_PresetOpaqueShader);

				// draw all views of the world
#ifdef DEBUG_LOGGING
				Int64 tSceneStart, tSceneEnd, tUIEnd;
				tSceneStart = Clock_Ticks();
#endif
				if( isUnitStageOpen() )
				{
					drawUnitStage();
					stepDynamicLights();		// the shell map fights on unseen and its scene's render is what fades its lights
				}
				else
					drawViews();
#ifdef DEBUG_LOGGING
				tSceneEnd = Clock_Ticks();
#endif

				// W3DView::draw has normally run the chain already, at the point where the world
				// was finished and before the health bars went over it.  This is the frame that
				// drew no view at all: without it the scene would sit in the offscreen texture with
				// the command bar drawn over a black screen.
				RenderPost::FinishFrame();

				// draw the user interface
				TheInGameUI->DRAW();

#ifdef DEBUG_LOGGING
				tUIEnd = Clock_Ticks();
				TheSceneDrawMS = w3dElapsedMS( tSceneStart, tSceneEnd );
				TheUIDrawMS = w3dElapsedMS( tSceneEnd, tUIEnd );
				TheSceneDrawCalls = DX8Wrapper::Get_Draw_Calls();
#endif

				// end of video example code

				//
				// The movie goes down before the cursor, not after it. Drawn the other way round a
				// full screen video covered the pointer, so through the intro and every in-game
				// cinematic there was nothing on screen to aim the click with.
				//
				if ( m_videoStream && m_videoBuffer )
				{
					drawVideoBuffer( m_videoBuffer, 0, 0, getWidth(), getHeight() );
				}

				// draw the mouse
				if( TheMouse )
					TheMouse->DRAW();

				if( m_copyrightDisplayString )
				{
					Int x, y, dX, dY;
					m_copyrightDisplayString->getSize(&dX, &dY);
					x = (getWidth() / 2) - (dX /2);
					y = getHeight()  - dY - 20 ;
					m_copyrightDisplayString->draw(x, y, GameMakeColor(0,0,0,255), GameMakeColor(0,0,0,0),0,0);
				}
				// render letter box before debug display so debug info isn't hidden
				renderLetterBox(now);

				// display cinematicText over the black
				if( m_cinematicText != AsciiString::TheEmptyString && m_cinematicTextFrames != 0)
				{
					DisplayString *displayString = TheDisplayStringManager->newDisplayString();

					// set word wrap if neccessary

					Int wordWrapWidth = TheDisplay->getWidth() - 20;
					displayString->setWordWrap( wordWrapWidth );
					displayString->setWordWrapCentered( TRUE );

					UnicodeString text;
					text.translate( m_cinematicText );
					displayString->setText( text );
					Color color = GameMakeColor( 255, 255, 255, 255 );  // white
					Color backColor = GameMakeColor( 0, 0, 0, 0 );      // black
					displayString->setFont( m_cinematicFont );
					Int height = TheDisplay->getHeight() * .9;

					Int width;
					if( displayString->getWidth() > TheDisplay->getWidth() )
						width = 20;
					else
						width = ( TheDisplay->getWidth() - displayString->getWidth() ) / 2;
					displayString->draw( width, height, color, backColor );

					// counted in passes; a picture drawn again beside a tick is not one
					if (!drawAgain)
						m_cinematicTextFrames--;
				}

				if ( m_debugDisplayCallback )
				{
					// draw the current debug display
					drawCurrentDebugDisplay();
				}

#if defined(_DEBUG) || defined(_INTERNAL)
				if (TheGlobalData->m_benchmarkTimer > 0)
				{
					drawFPSStats();
				}
#endif


#if defined(_DEBUG) || defined(_INTERNAL)
				if (TheGlobalData->m_debugShowGraphicalFramerate)
				{
					drawFramerateBar();
				}
#endif

#ifdef PERF_TIMERS
				TheGraphDraw->render();
				TheGraphDraw->clear();
#endif
				// last of the 2D overlays, so the console covers everything it drops over
				if( TheGameConsole )
					TheGameConsole->render();

				if (s_screenShotPending)
				{
					s_screenShotPending = FALSE;
					saveScreenShot();
				}
				captureVideoFrame();
				// render is all done!  -directorrecord's corner window is for the recording only and is
				// never presented: the frame drawn next over it is
				WW3D::End_Render(!TheObserverCamera.isDrawingSecond());

				/* A pipeline is compiled and a texture copied the first time it reaches a Direct3D 11
					 draw, which is the frame a new explosion first shows up on.  A frame that spent more
					 than a few milliseconds doing that says so, with the logic frame to set beside the
					 SLOW PASS line it caused. */
				{
					const double DX11_FRAME_COST_REPORT_MS = 5.0;
					double pipelineMS = 0.0;
					unsigned pipelines = 0;
					double textureMS = 0.0;
					unsigned textures = 0;
					unsigned depthCopies = 0;
					unsigned constantWrites = 0;
					unsigned constantRenames = 0;
					Direct3D11_Take_Frame_Cost( pipelineMS, pipelines, textureMS, textures, depthCopies,
						constantWrites, constantRenames );
					if( pipelineMS + textureMS > DX11_FRAME_COST_REPORT_MS )
						DEBUG_LOG(("DX11 FRAME COST frame %d: %u pipelines built in %.1f ms, %u textures copied in %.1f ms, %u soft particle depth copies, %u constant writes, %u renames\n",
							TheGameLogic->getFrame(), pipelines, pipelineMS, textures, textureMS, depthCopies,
							constantWrites, constantRenames));

					/* Once a second in a match, what the GPU's own clock says the frames cost and how
						 long it sat idle between them: busy well under 100% beside a low frame rate is a
						 frame held up on the CPU side, not by the card. */
					const char *gpuReport = Direct3D11_Take_GPU_Report();
					if( gpuReport && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() )
						DEBUG_LOG(("DX11 GPU frame %d: %s\n", TheGameLogic->getFrame(), gpuReport));

					long presentResult = 0;
					if( Direct3D11_Take_Present_Failure( presentResult ) )
						DEBUG_LOG(("DX11 PRESENT refused at frame %d: 0x%08X, logged once\n",
							TheGameLogic->getFrame(), (UnsignedInt)presentResult));

					/* A removed device (a driver reset after a GPU hang, a driver update, the card gone)
						 never presents again.  The game used to play on blind until the player killed it,
						 which reached us as a crash report with nothing in it.  No re-creation: the crash
						 report names the reason instead. */
					const long removedReason = Direct3D11_Device_Removed_Reason();
					if( removedReason != 0 )
					{
						if( TheGameLogic->isInShellGame() )
						{
							OptionPreferences options;
							Shell_rememberMenuMapHung( options );
							options.write();
						}
						/* Mostly an integrated GPU hanging under High or above (reports 5051-5053, 5071-5073), so
							 the box tells the player what to change, in his language (UTF-8; ReleaseCrash shows it). */
						char reason[ 1024 ];
						snprintf( reason, ARRAY_SIZE(reason), "Graphics device removed at frame %d (DXGI reason 0x%08X): the graphics driver reset or the graphics card stopped responding\n\n%s",
							TheGameLogic->getFrame(), (UnsignedInt)removedReason,
							TheGameText ? WideCharAsUtf8( TheGameText->fetch( "GUI:GraphicsDeviceRemovedHint" ).str() ).str() : "" );
						ReleaseCrash( reason );
					}
				}

				/* End_Render is where a lost device is noticed and reset, and that reset is the most
					 dangerous thing this process does: it hands every default-pool resource back and asks
					 the driver to rebuild the swap chain.  WW3D2 is built without RELEASE_DEBUG_LOGGING, so its own
					 "Resetting device" line does not exist in a shipping build and the log went straight
					 from an ordinary frame to a crash dump.  This is on the GameEngineDevice side of the
					 fence, where logging is compiled in. */
				{
					static Bool s_wasDeviceLost = FALSE;
					const Bool lost = DX8Wrapper::Is_Device_Lost();
					if (lost != s_wasDeviceLost)
					{
						s_wasDeviceLost = lost;
						DEBUG_LOG(("Direct3D device %s\n",
							lost ? "LOST - End_Render will try to reset it" : "recovered"));
					}
				}
			}
			else
			{
				if (couldRender)
				{
					couldRender = false;
					DEBUG_LOG(("Could not do WW3D::Begin_Render()!  Are we ALT-Tabbed out?\n"));
				}
			}
		}
		else
		{
			// A replay's fast forward and a seek draw one frame a game second, and only the draw
			// faded and parked the light pulses, so the frame after a seek was lit by its muzzle flashes.
			stepDynamicLights();
		}
#ifdef DEBUG_LOGGING
		if (tOverlapStart)
			TheOverlapWindowMS += w3dElapsedMS( tOverlapStart, Clock_Ticks() );
#endif
		drawAgain = drawAgainBesideTick( overlapWindow,
			(Real)( (double)( Clock_Ticks() - pictureStart ) * 1000.0 / (double)Clock_Ticks_Per_Second() ) );
		if (drawAgain)
		{
			GameEngine_noteExtraPicture();
			continue;
		}

		if (TheScriptEngine->isTimeFrozenDebug() || TheScriptEngine->isTimeFrozenScript() || TheGameLogic->isGamePaused())
		{
			freezeTime = false; // We're frozen for debug or for pause, and need to continue out of the loop.
		}

		// A scripted pan holds us in here for seconds - keep the window responsive
		// (same pattern as LoadScreen::update).
		if (loopForCameraMovement)
			TheGameEngine->serviceWindowsOS();

	} while (drawAgain || (loopForCameraMovement && !TheTacticalView->isCameraMovementFinished()));
	overlapWindow.close();

	// R1: the logic transforms back on every model, before picking (the message stream) and the logic.
	smoothMotionRestore();

	// LOGIC-THREAD.md phase 3, step 3b: the tick that ran beside the render hands the client its work here,
	// after the restore, so the transforms it gives the models are the ones they keep
	const Int64 tFlushStart = Clock_Ticks();
	LogicThread::flushOverlap();
	GameEngine_notePark( PARK_FLUSH, tFlushStart );

#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_disableOverhead) {
		goto AGAIN;
	}
#endif
}  // end draw

#define LETTER_BOX_FADE_TIME	1000.0f		///1000 ms.

/** Render letter-box border at top/bottom of display
*/
void W3DDisplay::renderLetterBox(UnsignedInt currentTime)
{
		if (m_letterBoxEnabled)
		{	if (m_letterBoxFadeLevel != 1.0f)
			{
				m_letterBoxFadeLevel = (currentTime - m_letterBoxFadeStartTime)/LETTER_BOX_FADE_TIME;
				if (m_letterBoxFadeLevel > 1.0f)
					m_letterBoxFadeLevel = 1.0f;
			}

			UnsignedInt lbcolor = (Int)(m_letterBoxFadeLevel * 255.0f) << 24;

#ifdef SLIDE_LETTERBOX
			Int height = (Int)(getHeight() * 0.12f * m_letterBoxFadeLevel);
			TheTacticalView->setOrigin(0, height);
#else
			drawFillRect( 0, 0, m_width, (m_height-(m_width / m_letterBoxAspect))*0.5f, lbcolor );
			drawFillRect( 0, m_height-(m_height-(m_width / m_letterBoxAspect))*0.5f, m_width, m_height, lbcolor );
#endif
		}
		else
		{	//letter box is disabled, but may still be fading out
			if (m_letterBoxFadeLevel != 0.0f)
			{
				m_letterBoxFadeLevel = 1.0f - (currentTime - m_letterBoxFadeStartTime)/LETTER_BOX_FADE_TIME;
				if (m_letterBoxFadeLevel < 0.0f)
					m_letterBoxFadeLevel = 0.0f;

				UnsignedInt lbcolor = (Int)(m_letterBoxFadeLevel * 255.0f) << 24;

#ifdef SLIDE_LETTERBOX
				Int height = (Int)(getHeight() * 0.12f * m_letterBoxFadeLevel);
				TheTacticalView->setOrigin(0, height);
#else
				drawFillRect( 0, 0, m_width, (m_height-(m_width / m_letterBoxAspect))*0.5f, lbcolor );
				drawFillRect( 0, m_height-(m_height-(m_width / m_letterBoxAspect))*0.5f, m_width, m_height, lbcolor );
#endif
			}
			else
			{	//box has finished fading out
#ifdef SLIDE_LETTERBOX
				TheTacticalView->setOrigin(0, 0);
#else
				m_letterBoxEnabled = FALSE;
#endif
			}
		}
}

Bool W3DDisplay::isLetterBoxFading(void)
{
	if (m_letterBoxEnabled && m_letterBoxFadeLevel != 1.0f)
		return TRUE;
	if (!m_letterBoxEnabled && m_letterBoxFadeLevel != 0.0f)
		return TRUE;
	return FALSE;
}

//WST 10/2/2002 added query function.  JSC Integrated 5/20/03
Bool W3DDisplay::isLetterBoxed(void)
{
	return (m_letterBoxEnabled);
}

// W3DDisplay::createLightPulse ===============================================
/** Create a "light pulse" which is a dynamic light that grows, decays 
	* and vanishes over several frames */
//=============================================================================
void W3DDisplay::createLightPulse( const Coord3D *pos, const RGBColor *color, 
																	 Real innerRadius, Real attenuationWidth, 
																	 UnsignedInt increaseFrameTime, 
																	 UnsignedInt decayFrameTime//, Bool donut
																	 )
{
	if (innerRadius+attenuationWidth<2.0*PATHFIND_CELL_SIZE_F + 1.0f) {
		return; // it basically won't make any visual difference.  jba.
	}
	W3DDynamicLight * theDynamicLight = m_3DScene->getADynamicLight();
	// turn it on.
	theDynamicLight->setEnabled(true);

	theDynamicLight->Set_Ambient( Vector3( color->red, color->green, color->blue ) );
	theDynamicLight->Set_Diffuse( Vector3( color->red, color->green, color->blue) );
	theDynamicLight->Set_Position(Vector3(pos->x, pos->y, pos->z));
	theDynamicLight->Set_Far_Attenuation_Range(innerRadius, innerRadius + attenuationWidth);
	theDynamicLight->setFrameFade(increaseFrameTime, decayFrameTime);
	theDynamicLight->setDecayRange();
	theDynamicLight->setDecayColor();
	//theDynamicLight->setDonut(donut);
	// (gth) CNC3 enable far attenuation.  C&C3 defaults to disabled.  Must enable to match Generals. MW 8-06-03
	theDynamicLight->Set_Flag(LightClass::FAR_ATTENUATION,true);
}

void W3DDisplay::waitForFrameQueue( void )
{
	Direct3D11_Wait_For_Frame();
	// The Low Latency option's sleep comes after the queue's wait and before the input is read,
	// once a pass; a changed setting reaches the driver here, so Accept applies it mid-match.
	const char *latencyReport = Direct3D11_Low_Latency( TheGlobalData->m_lowLatency );
	if( latencyReport )
		DEBUG_LOG(( "LOWLATENCY: %s\n", latencyReport ));
	const char *frameGenReport = Direct3D11_Frame_Generation( TheGlobalData->m_frameGeneration != FALSE );
	if( frameGenReport )
		DEBUG_LOG(( "FRAMEGEN: %s\n", frameGenReport ));
	for( const char *dlssReport = Direct3D11_Take_Dlss_Report(); dlssReport; dlssReport = Direct3D11_Take_Dlss_Report() )
		DEBUG_LOG(( "DLSS: %s\n", dlssReport ));
	Direct3D11_Latency_Sleep();
}

void W3DDisplay::stepDynamicLights( void )
{
	m_3DScene->stepDynamicLights();
}

void W3DDisplay::toggleLetterBox(void)
{
	m_letterBoxEnabled = !m_letterBoxEnabled;
	m_letterBoxFadeStartTime = Clock_Milliseconds();

	//WST  9/18/2002 This is not a script api to prevent cheat. JSC Integrated 5/20/03
	if( TheTacticalView )
	{
		TheTacticalView->setZoomLimited( !m_letterBoxEnabled );
	}  
}

void W3DDisplay::enableLetterBox(Bool enable)
{
	if (enable)
	{
		if (!m_letterBoxEnabled)
		{	//letterbox mode not previously enabled
			m_letterBoxEnabled = TRUE;
			m_letterBoxFadeStartTime = Clock_Milliseconds();

			//WST  9/18/2002 - This is not a script api to prevent cheat.  JSC Integrated 5/20/03
			if( TheTacticalView )
			{
				TheTacticalView->setZoomLimited( 0 );
			}  
		}
	}
	else
	{
		if (m_letterBoxEnabled)
		{	//letterbox mode no previously disabled
			m_letterBoxEnabled = FALSE;
			m_letterBoxFadeStartTime = Clock_Milliseconds();

			//WST  9/18/2002. JSC Integrated 5/20/03
			if( TheTacticalView )
			{
				TheTacticalView->setZoomLimited( 1 );
			}
		}
	}
}

// W3DDisplay::setTimeOfDay ===================================================
/** */
//=============================================================================
void W3DDisplay::setTimeOfDay( TimeOfDay tod )
{
	const GlobalData::TerrainLighting *ol=&TheGlobalData->m_terrainObjectsLighting[tod][0];

	if( m_3DScene )
	{
		m_3DScene->Set_Ambient_Light( Vector3(ol->ambient.red, ol->ambient.green, ol->ambient.blue) );
	}

	for (Int i=0; i<LightEnvironmentClass::MAX_LIGHTS; i++)
	{
		if( m_myLight[i] )
		{
			ol=&TheGlobalData->m_terrainObjectsLighting[tod][i];

			m_myLight[i]->Set_Ambient( Vector3( 0.0f, 0.0f, 0.0f ) );
			m_myLight[i]->Set_Diffuse( Vector3(ol->diffuse.red, ol->diffuse.green, ol->diffuse.blue ) );
			m_myLight[i]->Set_Specular( Vector3(0,0,0) );
			Matrix3D mtx;
			mtx.Set(Vector3(1,0,0), Vector3(0,1,0), Vector3(ol->lightPos.x, ol->lightPos.y, ol->lightPos.z), Vector3(0,0,0));
			m_myLight[i]->Set_Transform(mtx);
		}
	}
	if(TheTerrainRenderObject) {
		TheTerrainRenderObject->setTimeOfDay(tod);
		TheTacticalView->forceRedraw();
	}
}

// W3DDisplay::setup2D ========================================================
/** Get the 2D renderer ready for the geometry a drawing call is about to add.  Returns TRUE when
	* the renderer was emptied for it and the caller has to set its state up - the texture it wants,
	* or none - and FALSE when a batch is already open in exactly that state and the call may simply
	* add to it.  Whatever was waiting in a state this call cannot share is drawn first, so nothing
	* ever changes the order things appear in. */
//=============================================================================
Bool W3DDisplay::setup2D( const Image *image, Bool batchable )
{

	if( m_batch2D && batchable && m_batch2DOpen && m_batch2DKeepOpen && m_batch2DImage == image )
		return FALSE;		// what is waiting was set up for exactly this: add to it

	flush2D();

	m_batch2DImage = image;
	m_batch2DKeepOpen = batchable;
	m_batch2DOpen = TRUE;
	m_2DRender->Reset();
	return TRUE;

}  // end setup2D

// W3DDisplay::finish2D =======================================================
/** The geometry is in.  Outside a batch - and for the calls whose renderer state nobody else can
	* share - that means draw it now, which is what every one of these calls always did. */
//=============================================================================
void W3DDisplay::finish2D( void )
{

	if( m_batch2D == FALSE || m_batch2DKeepOpen == FALSE )
		flush2D();

}  // end finish2D

// W3DDisplay::flush2D ========================================================
/** Draw whatever is waiting in the 2D renderer. */
//=============================================================================
void W3DDisplay::flush2D( void )
{

	if( m_batch2DOpen )
	{
		m_2DRender->Render();
		m_batch2DOpen = FALSE;
		m_batch2DKeepOpen = FALSE;
		m_batch2DImage = NULL;
	}

}  // end flush2D

// W3DDisplay::beginBatch2D ===================================================
//=============================================================================
void W3DDisplay::beginBatch2D( void )
{
	if( isRecording() ) { record( [=]() { beginBatch2D(); } ); return; }

	flush2D();
	m_batch2D = TRUE;

}  // end beginBatch2D

// W3DDisplay::endBatch2D =====================================================
//=============================================================================
void W3DDisplay::endBatch2D( void )
{
	if( isRecording() ) { record( [=]() { endBatch2D(); } ); return; }

	flush2D();
	m_batch2D = FALSE;

}  // end endBatch2D

// W3DDisplay::flushBatch2D ===================================================
/** draw what the batch is holding, for a caller that is about to draw around it */
//=============================================================================
void W3DDisplay::flushBatch2D( void )
{
	if( isRecording() ) { record( [=]() { flushBatch2D(); } ); return; }

	flush2D();

}  // end flushBatch2D

// W3DDisplay::replayShifted ==================================================
/** The 2D renderer turns a corner into screen space as it is added, so a coordinate range moved by
	* the shift moves every quad the list adds; strings add the shift themselves (getReplayShift). */
//=============================================================================
void W3DDisplay::replayShifted( DrawCalls &calls, Int dx, Int dy )
{
	if( dx == 0 && dy == 0 )
	{
		replay( calls );
		return;
	}
	flush2D();
	m_2DRender->Set_Coordinate_Range( RectClass( -dx, -dy, (Real)getWidth() - dx, (Real)getHeight() - dy ) );
	m_replayShift.x = dx;
	m_replayShift.y = dy;
	replay( calls );
	flush2D();
	m_replayShift.x = 0;
	m_replayShift.y = 0;
	m_2DRender->Set_Coordinate_Range( RectClass( 0, 0, getWidth(), getHeight() ) );

}  // end replayShifted

// W3DDisplay::drawLine =======================================================
/** draw a line on the display in pixel coordinates with the specified color */
//=============================================================================
void W3DDisplay::drawLine( Int startX, Int startY,
													 Int endX, Int endY,
													 Real lineWidth,
													 UnsignedInt lineColor )
{
	if( isRecording() ) { record( [=]() { drawLine( startX, startY, endX, endY, lineWidth, lineColor ); } ); return; }

	if( setup2D( NULL, TRUE ) )
		m_2DRender->Enable_Texturing( FALSE );
	m_2DRender->Add_Line( Vector2( startX, startY ), Vector2( endX, endY ),
												lineWidth, lineColor );
	finish2D();

}  // end drawLine

// W3DDisplay::drawLine =======================================================
/** draw a line on the display in pixel coordinates with the specified color */
//=============================================================================
void W3DDisplay::drawLine( Int startX, Int startY, 
													 Int endX, Int endY, 
													 Real lineWidth,
													 UnsignedInt lineColor1,UnsignedInt lineColor2 )
{
	if( isRecording() ) { record( [=]() { drawLine( startX, startY, endX, endY, lineWidth, lineColor1, lineColor2 ); } ); return; }

	if( setup2D( NULL, TRUE ) )
		m_2DRender->Enable_Texturing( FALSE );
	m_2DRender->Add_Line( Vector2( startX, startY ), Vector2( endX, endY ),
												lineWidth, lineColor1, lineColor2 );
	finish2D();

}  // end drawLine


// W3DDisplay::drawOpenRect ===================================================
//=============================================================================
void W3DDisplay::drawOpenRect( Int startX, Int startY, Int width, Int height,
															 Real lineWidth, UnsignedInt lineColor )
{
	if( isRecording() ) { record( [=]() { drawOpenRect( startX, startY, width, height, lineWidth, lineColor ); } ); return; }

	if (m_isClippedEnabled)
	{
		ICoord2D start, end, returnStart, returnEnd;
		start.x = startX;
		start.y = startY;

		end.x = start.x;
		end.y = start.y + height;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);
			
		end.x = start.x + width;
		end.y = start.y;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		start.x = startX + width;
		start.y = startY;
		end.x = start.x;
		end.y = start.y + height;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		start.x = startX;
		start.y = startY + height;
		end.x = start.x + width;
		end.y = start.y;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);
	}
	else
	{
		if( setup2D( NULL, TRUE ) )
			m_2DRender->Enable_Texturing( FALSE );

		m_2DRender->Add_Outline( RectClass( startX, startY,
																				startX + width, startY + height ),
														 lineWidth, lineColor );

		finish2D();
	}

}  // end drawOpenRect

// W3DDisplay::drawFillRect ===================================================
//=============================================================================
void W3DDisplay::drawFillRect( Int startX, Int startY, Int width, Int height,
															 UnsignedInt color )
{
	if( isRecording() ) { record( [=]() { drawFillRect( startX, startY, width, height, color ); } ); return; }

	if( setup2D( NULL, TRUE ) )
		m_2DRender->Enable_Texturing( FALSE );
	m_2DRender->Add_Rect( RectClass( startX, startY,
																	 startX + width, startY + height ),
												0, 0, color );

	finish2D();

}  // end drawFillRect

void W3DDisplay::drawRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color)
{
	if( isRecording() ) { record( [=]() { drawRectClock( startX, startY, width, height, percent, color ); } ); return; }
	// sanity
	if(percent < 1 || percent > 100)
		return;

	if( setup2D( NULL, TRUE ) )
		m_2DRender->Enable_Texturing( FALSE );

// The rectanges are numberd as follows
//(x,y)	|---------|
//			| 4  | 1  |
//			|----+----|
//			| 3  | 2  |
//			|---------| (x + width, y + width)
//	
	// we're done, lets just draw one rectangle for it all.
	if(percent == 100)
	{
		m_2DRender->Add_Rect(RectClass( startX, startY, 
																		startX + width, startY + height), 0,0, color);
	}
	else if( percent> 75)
	{
		//rectangle #1 & 2
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY, 
																		startX + width, startY + height), 0,0, color);
		// rectangle #3
		m_2DRender->Add_Rect(RectClass( startX, startY + height/2, 
																		startX + width/2, startY + height), 0,0, color);
		// draw the part of rectangle 4
		Real remain = percent - 75;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX, startY), 
													Vector2(startX, startY + height/2),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
			
			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX, startY), 
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + (width/2 * percentDraw), startY),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX, startY + height/2 - (height/2 * percentDraw)), 
													Vector2(startX, startY + height/2),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}

	}
	else if( percent > 50)
	{
		//rectangle #1 & 2
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY, 
																		startX + width, startY + height), 0,0, color);
		// draw the part of rectangle 3
		Real remain = percent - 50;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2), 
													Vector2(startX, startY + height),
													Vector2(startX + width/2, startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
			
			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX, startY + height - (height/2 * percentDraw)), 
													Vector2(startX, startY + height),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height),  
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width/2 - ( width/2 * percentDraw), startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}
	else if(percent > 25)
	{
		// rectangel #1
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY, 
																		startX + width, startY + height/2), 0,0, color);
		// draw the part of rectangle 2
		Real remain = percent - 25;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2), 
													Vector2(startX + width, startY + height),
													Vector2(startX + width, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
			
			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2), 
													Vector2(startX + width - (width/2 * percentDraw), startY + height),
													Vector2(startX + width, startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width, startY + height/2),  
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY + height/2 + ( height/2 * percentDraw)),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}
	else
	{
				// draw the part of rectangle 1
		
		if(percent > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY), 
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
			
			// draw the part of triangle
			Real percentDraw = (Real)(percent - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX + width, startY),
													Vector2(startX + width/2, startY + height/2), 
													Vector2(startX + width, startY + (height/2 * percentDraw)),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(percent)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY),  
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width/2 + (width/2 * percentDraw), startY ),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}

	finish2D();

}


//--------------------------------------------------------------------------------------------------------------------
// W3DDisplay::drawRemainingRectClock
// Variation added by Kris -- October 2002
// This version will overlay a clock progress from the specified percentage to 100%. Essentially, this function will
// "reveal" an icon as it progresses towards completion.
//--------------------------------------------------------------------------------------------------------------------
void W3DDisplay::drawRemainingRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color)
{
	if( isRecording() ) { record( [=]() { drawRemainingRectClock( startX, startY, width, height, percent, color ); } ); return; }
	// sanity
	if( percent < 0 || percent > 99 )
		return;

	if( setup2D( NULL, TRUE ) )
		m_2DRender->Enable_Texturing( FALSE );

// The rectanges are numbered as follows
//(x,y)	|---------|
//			| 4  | 1  |
//			|----+----|
//			| 3  | 2  |
//			|---------| (x + width, y + width)
//	

	Int midX = startX + width/2;
	Int midY = startY + height/2;
	Int endX = startX + width;
	Int endY = startY + height;
	Int halfWidth = width/2;
	Int halfHeight = height/2;

	if( percent == 0 )
	{
		// We just started, so draw the entire remaining rectangle.
		// #1, #2, #3, and #4
		m_2DRender->Add_Rect( RectClass( startX, startY, endX, endY ), 0, 0, color );
	}
	else if( percent < 25 )
	{
		//1-25%
		//-----

		//Rectangle #3 & 4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, endY ), 0, 0, color );
		
		//Rectangle #2
		m_2DRender->Add_Rect( RectClass( midX, midY, endX, endY ), 0, 0, color );

		//Handle rectangle #1 than needs partial rendering.
		if( percent < 13 )
		{
			//1-12%
  		//-----

			//Draw the 2nd half of rectangle #1
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, midY ), Vector2( endX, startY ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #1
			Real percentDraw = (Real)( 13 - percent ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, startY ), Vector2( endX - halfWidth * percentDraw, startY ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//13-24%
			//------

			//Draw the last part of the 2nd half of rectangle #1
			Real percentDraw = (Real)( percent - 13 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, midY ), Vector2( endX, startY + halfHeight * percentDraw ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else if( percent < 50 )
	{
		//25-49%
		//------

		//rectangle #3 & 4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, endY ), 0, 0, color );

		//Handle rectangle #2 that needs partial rendering.
		if( percent < 38 )
		{
			//25-37%
  		//-----

			//Draw the 2nd half of rectangle #2
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, endY ), Vector2( endX, endY ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #2
			Real percentDraw = (Real)( percent - 25 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, endY ), Vector2( endX, midY + halfHeight * percentDraw ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//38-49%
			//------

			//Draw the last part of the 2nd half of rectangle #1
			Real percentDraw = (Real)( percent - 38 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, endY ), Vector2( endX - halfWidth * percentDraw, endY ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else if( percent < 75 )
	{
		//50-74%
		//------

		//Rectangle #4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, midY ), 0, 0, color );

		//Handle rectangle #3 that needs partial rendering.
		if( percent < 63 )
		{
			//50-62%
  		//-----

			//Draw the 2nd half of rectangle #3
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, midY ), Vector2( startX, endY ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #3
			Real percentDraw = (Real)( percent - 50 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, endY ), Vector2( midX - halfWidth * percentDraw, endY ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//62-74%
			//------

			//Draw the last part of the 2nd half of rectangle #3
			Real percentDraw = (Real)( percent - 62 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, midY ), Vector2( startX, endY - halfHeight * percentDraw ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else
	{
		//75-99%
		//------
		
		//Handle rectangle #4 that needs partial rendering.
		if( percent < 87 )
		{
			//75-87%
  		//-----

			//Draw the 2nd half of rectangle #4
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, startY ), Vector2( startX, startY ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #4
			Real percentDraw = (Real)( percent - 75 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, startY ), Vector2( startX, midY - halfHeight * percentDraw ), 
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//88-99%
			//------

			//Draw the last part of the 2nd half of rectangle #4
			Real percentDraw = (Real)( percent - 88 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, startY ), Vector2( startX + halfWidth * percentDraw, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}

	finish2D();
}


// W3DDisplay::drawImage ======================================================
/** Draws an images at the screen coordinates and keeps it within the end
	* screen coords specified */
//=============================================================================
void W3DDisplay::drawImage( const Image *image, Int startX, Int startY, 
														Int endX, Int endY, Color color, DrawImageMode mode)
{

	// sanity
	if( image == NULL )
		return;
	if( isRecording() ) { record( [=]() { drawImage( image, startX, startY, endX, endY, color, mode ); } ); return; }

	// !!
	// Remember to update the GUIEditDisplay::drawImage when you make
	// changes to this, it technically uses W3D code to render itself,
	// but it not derived on the W3DDisplay
	// !!

	const Region2D *uv = image->getUV();

	Bool doAlphaReset=FALSE;

	//
	// only the plain alpha mode - what nearly every image is drawn in - can share a batch: the
	// others leave the renderer in a state of their own and have to put it back afterwards.
	//
	if( setup2D( image, mode == DRAW_IMAGE_ALPHA ) )
	{
		m_2DRender->Enable_Texturing( TRUE );

		///@todo: Why are we alpha blending all images?  Reduces our fillrate. -MW
		switch (mode)
		{
			case DRAW_IMAGE_ALPHA:	//nothing to do since alpha is the default state
				break;
			case DRAW_IMAGE_GRAYSCALE:
				m_2DRender->Enable_Grayscale(true);
				break;
			case DRAW_IMAGE_ADDITIVE:
				m_2DRender->Enable_Additive(true);
				doAlphaReset = TRUE;
				break;
			case DRAW_IMAGE_SOLID:
				m_2DRender->Enable_Additive(false);
				m_2DRender->Enable_Alpha(false);
				doAlphaReset = TRUE;
			default:
				break;
		}

		// if we have raw texture data we will use it, otherwise we are referencing filenames
		if( BitTest( image->getStatus(), IMAGE_STATUS_RAW_TEXTURE ) )
			m_2DRender->Set_Texture( (TextureClass *)(image->getRawTextureData()) );
		else
			m_2DRender->Set_Texture( image->getFilename().str() );
	}

	RectClass screen_rect(startX,startY,endX,endY);
	RectClass uv_rect(uv->lo.x,uv->lo.y,uv->hi.x,uv->hi.y);

	if (m_isClippedEnabled)
	{	//need to clip this quad to clip rectangle

		//
		//	Check for completely clipped
		//
		if (	endX <= m_clipRegion.lo.x ||
				endY <= m_clipRegion.lo.y)
		{
			return;	//nothing to render
		} else {
			RectClass clipped_rect;
			RectClass clipped_uv_rect;

			if( BitTest( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
			{

	
				//
				//	Clip the polygons to the specified area
				//
				
				clipped_rect.Left		= __max (screen_rect.Left, m_clipRegion.lo.x);
				clipped_rect.Right	= __min (screen_rect.Right, m_clipRegion.hi.x);
				clipped_rect.Top		= __max (screen_rect.Top, m_clipRegion.lo.y);
				clipped_rect.Bottom	= __min (screen_rect.Bottom, m_clipRegion.hi.y);

				//
				//	Clip the texture to the specified area
				//
				
				float percent				= ((clipped_rect.Left - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Top		= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Right - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Bottom	= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Top - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Right	= uv_rect.Right - (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Bottom - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Left		= uv_rect.Right - (uv_rect.Width () * percent);
			}
			else

			{
			
				//
				//	Clip the polygons to the specified area
				//
				
				clipped_rect.Left		= __max (screen_rect.Left, m_clipRegion.lo.x);
				clipped_rect.Right	= __min (screen_rect.Right, m_clipRegion.hi.x);
				clipped_rect.Top		= __max (screen_rect.Top, m_clipRegion.lo.y);
				clipped_rect.Bottom	= __min (screen_rect.Bottom, m_clipRegion.hi.y);

				//
				//	Clip the texture to the specified area
				//
				
				float percent				= ((clipped_rect.Left - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Left		= uv_rect.Left + (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Right - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Right	= uv_rect.Left + (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Top - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Top		= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Bottom - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Bottom	= uv_rect.Top + (uv_rect.Height () * percent);
			}

			//
			//	Use the clipped rectangles to render
			//
			screen_rect = clipped_rect;
			uv_rect		= clipped_uv_rect;
		}
	}

	// if rotated 90 degrees clockwise we have to adjust the uv coords
	if( BitTest( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
	{

		m_2DRender->Add_Tri( Vector2( screen_rect.Left, screen_rect.Top ), 
												 Vector2( screen_rect.Left, screen_rect.Bottom ),
												 Vector2( screen_rect.Right, screen_rect.Top ),
												 Vector2( uv_rect.Right, uv_rect.Top),
												 Vector2( uv_rect.Left, uv_rect.Top),
												 Vector2( uv_rect.Right, uv_rect.Bottom ),
												 color );

		m_2DRender->Add_Tri( Vector2( screen_rect.Right, screen_rect.Bottom ),
												 Vector2( screen_rect.Right, screen_rect.Top ),
												 Vector2( screen_rect.Left, screen_rect.Bottom ),
												 Vector2( uv_rect.Left, uv_rect.Bottom ),
												 Vector2( uv_rect.Right, uv_rect.Bottom ),
												 Vector2( uv_rect.Left, uv_rect.Top ),
												 color );

	}  // end if
	else
	{

		// just draw as normal
		m_2DRender->Add_Quad( screen_rect, uv_rect, color );

	}  // end else

	finish2D();

	//reset to default states for next time this method is called.
	if( mode != DRAW_IMAGE_ALPHA )
	{
		m_2DRender->Enable_Grayscale(false);	//never leave it in this mode
		if (doAlphaReset)
			m_2DRender->Enable_Alpha(true);
	}

}  // end drawImage

// W3DDisplay::drawImageWedge =================================================
/** The part of an image fit in the box that a wedge from the box's centre covers: a fan of
	* triangles from the centre to the box's edge, a point where the wedge starts, one at every box
	* corner it passes and one where it ends, so each triangle's far side lies on one edge and the
	* fan covers the wedge inside the box exactly.  The UVs are the image's at each point.  Plain
	* alpha only, no clip region, and a rotated image is drawn whole. */
//=============================================================================
void W3DDisplay::drawImageWedge( const Image *image, Int startX, Int startY, Int endX, Int endY,
																 Real fromDegrees, Real sweepDegrees, Color color )
{
	if( image == NULL || sweepDegrees == 0.0f || endX <= startX || endY <= startY )
		return;
	if( fabs( sweepDegrees ) >= 360.0f || BitTest( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
	{
		drawImage( image, startX, startY, endX, endY, color );
		return;
	}
	if( isRecording() ) { record( [=]() { drawImageWedge( image, startX, startY, endX, endY, fromDegrees, sweepDegrees, color ); } ); return; }

	if( sweepDegrees < 0.0f )
	{
		fromDegrees += sweepDegrees;
		sweepDegrees = -sweepDegrees;
	}
	const Real cx = 0.5f * ( startX + endX ), cy = 0.5f * ( startY + endY );
	const Real hw = 0.5f * ( endX - startX ), hh = 0.5f * ( endY - startY );

	// the angles to stop at: the wedge's ends and every corner between them, in order
	const Real corner = atan2f( hw, hh ) * 180.0f / PI;
	const Real CORNERS[ 4 ] = { corner, 180.0f - corner, 180.0f + corner, 360.0f - corner };
	Real stops[ 2 + 12 ];
	Int count = 0;
	stops[ count++ ] = fromDegrees;
	const Real base = 360.0f * floorf( fromDegrees / 360.0f );
	for( Int turn = 0; turn < 3; ++turn )
		for( Int k = 0; k < 4; ++k )
		{
			const Real at = base + 360.0f * turn + CORNERS[ k ];
			if( at > fromDegrees && at < fromDegrees + sweepDegrees )
				stops[ count++ ] = at;
		}
	stops[ count++ ] = fromDegrees + sweepDegrees;

	if( setup2D( image, TRUE ) )
	{
		m_2DRender->Enable_Texturing( TRUE );
		if( BitTest( image->getStatus(), IMAGE_STATUS_RAW_TEXTURE ) )
			m_2DRender->Set_Texture( (TextureClass *)(image->getRawTextureData()) );
		else
			m_2DRender->Set_Texture( image->getFilename().str() );
	}

	const Region2D *uv = image->getUV();
	const Vector2 centre( cx, cy );
	const Vector2 centreUV( 0.5f * ( uv->lo.x + uv->hi.x ), 0.5f * ( uv->lo.y + uv->hi.y ) );
	Vector2 last, lastUV;
	for( Int i = 0; i < count; ++i )
	{
		// the box's edge along the angle, clockwise from 12 o'clock with y down the screen
		const Real a = stops[ i ] * PI / 180.0f;
		const Real dx = sinf( a ), dy = -cosf( a );
		const Real reach = min( fabs( dx ) > 1.0e-6f ? hw / fabs( dx ) : 1.0e9f, fabs( dy ) > 1.0e-6f ? hh / fabs( dy ) : 1.0e9f );
		const Vector2 point( cx + dx * reach, cy + dy * reach );
		const Vector2 pointUV( uv->lo.x + ( uv->hi.x - uv->lo.x ) * ( point.X - startX ) / ( endX - startX ),
			uv->lo.y + ( uv->hi.y - uv->lo.y ) * ( point.Y - startY ) / ( endY - startY ) );
		// wound as drawImage's and drawRectClock's triangles are
		if( i > 0 )
			m_2DRender->Add_Tri( centre, point, last, centreUV, pointUV, lastUV, color );
		last = point;
		lastUV = pointUV;
	}

	finish2D();

}  // end drawImageWedge

// W3DDisplay::drawImageSector ================================================
/** The part of an image fit in the box that lies inside a ring's piece round (apexX, apexY): a strip of
	* quads between the two radii, one every four degrees or less, each corner's UV the image's at that
	* point of the box.  The piece is the caller's to keep inside the box.  Plain alpha, no clip region,
	* and a rotated image is drawn whole. */
//=============================================================================
void W3DDisplay::drawImageSector( const Image *image, Int startX, Int startY, Int endX, Int endY, Int apexX, Int apexY,
																	Real innerRadius, Real outerRadius, Real fromRadians, Real sweepRadians, Color color )
{
	if( image == NULL || sweepRadians == 0.0f || endX <= startX || endY <= startY || outerRadius <= innerRadius )
		return;
	if( BitTest( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
	{
		drawImage( image, startX, startY, endX, endY, color );
		return;
	}
	if( isRecording() ) { record( [=]() { drawImageSector( image, startX, startY, endX, endY, apexX, apexY, innerRadius, outerRadius, fromRadians, sweepRadians, color ); } ); return; }

	if( sweepRadians < 0.0f )
	{
		fromRadians += sweepRadians;
		sweepRadians = -sweepRadians;
	}
	const Real STEP = 4.0f * PI / 180.0f;
	const Int steps = max( 1, (Int)ceilf( sweepRadians / STEP ) );

	if( setup2D( image, TRUE ) )
	{
		m_2DRender->Enable_Texturing( TRUE );
		if( BitTest( image->getStatus(), IMAGE_STATUS_RAW_TEXTURE ) )
			m_2DRender->Set_Texture( (TextureClass *)(image->getRawTextureData()) );
		else
			m_2DRender->Set_Texture( image->getFilename().str() );
	}

	const Region2D *uv = image->getUV();
	const Real width = (Real)( endX - startX ), height = (Real)( endY - startY );
	Vector2 lastIn, lastOut, lastInUV, lastOutUV;
	for( Int i = 0; i <= steps; ++i )
	{
		const Real a = fromRadians + sweepRadians * i / steps;
		const Real dx = cosf( a ), dy = sinf( a );
		const Vector2 in( apexX + dx * innerRadius, apexY + dy * innerRadius );
		const Vector2 out( apexX + dx * outerRadius, apexY + dy * outerRadius );
		const Vector2 inUV( uv->lo.x + ( uv->hi.x - uv->lo.x ) * ( in.X - startX ) / width, uv->lo.y + ( uv->hi.y - uv->lo.y ) * ( in.Y - startY ) / height );
		const Vector2 outUV( uv->lo.x + ( uv->hi.x - uv->lo.x ) * ( out.X - startX ) / width, uv->lo.y + ( uv->hi.y - uv->lo.y ) * ( out.Y - startY ) / height );
		if( i > 0 )
		{
			// wound as drawImageWedge's triangles are
			m_2DRender->Add_Tri( lastIn, out, lastOut, lastInUV, outUV, lastOutUV, color );
			m_2DRender->Add_Tri( lastIn, in, out, lastInUV, inUV, outUV, color );
		}
		lastIn = in;
		lastOut = out;
		lastInUV = inUV;
		lastOutUV = outUV;
	}

	finish2D();

}  // end drawImageSector

/// the part of a sheet inside `uv` on a texture of its own, its hues turned; NULL while the device has no surface to give
static TextureClass *Make_Hue_Turned_Copy( TextureClass *sheet, const Region2D &uv, Real degrees )
{
	SurfaceClass *page = sheet->Get_Surface_Level();
	if( page == NULL )
		return NULL;
	SurfaceClass::SurfaceDescription size;
	page->Get_Description( size );
	const UnsignedInt left = REAL_TO_INT( uv.lo.x * size.Width + 0.5f ), top = REAL_TO_INT( uv.lo.y * size.Height + 0.5f );
	const UnsignedInt width = REAL_TO_INT( uv.width() * size.Width + 0.5f ), height = REAL_TO_INT( uv.height() * size.Height + 0.5f );

	SurfaceClass *cut = NEW_REF( SurfaceClass, ( width, height, WW3D_FORMAT_A8R8G8B8 ) );
	TextureClass *turned = NULL;
	if( cut->Peek_D3D_Surface() != NULL )
	{
		cut->Copy( 0, 0, left, top, width, height, page );
		cut->Hue_Shift( Vector3( degrees, 0.0f, 0.0f ) );
		turned = NEW_REF( TextureClass, ( cut, MIP_LEVELS_1 ) );
		turned->Get_Filter().Set_U_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
		turned->Get_Filter().Set_V_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	}
	REF_PTR_RELEASE( cut );
	REF_PTR_RELEASE( page );
	return turned;
}

// W3DDisplay::getImageForFireTint ============================================
/** Turned once and kept.  Out of the sheet as it was loaded, so an upscaled, translated or modded picture
	* is turned as well as EA's. */
//=============================================================================
const Image *W3DDisplay::getImageForFireTint( const Image *image, const RGBColor &tint )
{
	const Real FIRE_HUE = 30.0f;		// degrees: the orange EA paints its fire in
	if( image == NULL || BitTest( image->getStatus(), IMAGE_STATUS_RAW_TEXTURE ) || TheGlobalData->m_noRenderDevice )
		return image;

	for( size_t i = 0; i < m_tintedImages.size(); ++i )
	{
		const TintedImage &made = m_tintedImages[i];
		if( made.name == image->getName() && made.sheet == image->getFilename()
				&& made.tint.red == tint.red && made.tint.green == tint.green && made.tint.blue == tint.blue )
			return made.image;
	}

	TextureClass *sheet = m_assetManager->Get_Texture( image->getFilename().str(), MIP_LEVELS_1 );
	if( sheet == NULL )
		return image;
	if( !sheet->Is_Initialized() )
		TextureLoader::Request_Foreground_Loading( sheet );
	Vector3 hsv;
	RGB_To_HSV( hsv, Vector3( tint.red, tint.green, tint.blue ) );
	TextureClass *turned = Make_Hue_Turned_Copy( sheet, *image->getUV(), hsv.X - FIRE_HUE );
	REF_PTR_RELEASE( sheet );
	if( turned == NULL )
		return image;		// a lost device: the next call tries again

	Region2D whole;
	whole.lo.x = whole.lo.y = 0.0f;
	whole.hi.x = whole.hi.y = 1.0f;
	ICoord2D size = *image->getImageSize();
	const TintedImage made = { image->getName(), image->getFilename(), tint, newInstance(Image) };
	made.image->setName( made.name );
	made.image->setUV( &whole );
	made.image->setTextureWidth( size.x );
	made.image->setTextureHeight( size.y );
	made.image->setImageSize( &size );
	made.image->setRawTextureData( turned );
	made.image->setStatus( image->getStatus() | IMAGE_STATUS_RAW_TEXTURE );
	m_tintedImages.push_back( made );
	return made.image;
}

void W3DDisplay::freeTintedImages( void )
{
	for( size_t i = 0; i < m_tintedImages.size(); ++i )
	{
		( (TextureClass *)m_tintedImages[i].image->getRawTextureData() )->Release_Ref();
		m_tintedImages[i].image->deleteInstance();
	}
	m_tintedImages.clear();
}

// W3DDisplay::drawImageRibbon ================================================
/** Two triangles between each rung and the next, so the picture's rows stay where the caller put them
	* however the ribbon narrows. */
//=============================================================================
void W3DDisplay::drawImageRibbon( const Image *image, const std::vector< RibbonRung > &rungs, Real halfWidth, Bool mirrored,
																	Color color, DrawImageMode mode )
{
	if( image == NULL || rungs.size() < 2 )
		return;
	if( isRecording() ) { record( [=]() { drawImageRibbon( image, rungs, halfWidth, mirrored, color, mode ); } ); return; }

	const Coord2D &foot = rungs.front().middle, &head = rungs.back().middle;
	const Real length = hypotf( head.x - foot.x, head.y - foot.y );
	if( length < 1.0f )
		return;
	const Vector2 leftward( ( head.y - foot.y ) / length, -( head.x - foot.x ) / length );		// a climb up the screen has its left at -x

	const Bool additive = mode == DRAW_IMAGE_ADDITIVE;
	setup2D( image, FALSE );
	m_2DRender->Enable_Texturing( TRUE );
	if( additive )
		m_2DRender->Enable_Additive( true );
	if( BitTest( image->getStatus(), IMAGE_STATUS_RAW_TEXTURE ) )
		m_2DRender->Set_Texture( (TextureClass *)(image->getRawTextureData()) );
	else
		m_2DRender->Set_Texture( image->getFilename().str() );

	const Region2D *uv = image->getUV();
	const Real leftU = mirrored ? uv->hi.x : uv->lo.x, rightU = mirrored ? uv->lo.x : uv->hi.x;
	Vector2 lastLeft, lastRight;
	Real lastV = 0.0f;
	for( size_t rung = 0; rung < rungs.size(); ++rung )
	{
		const Vector2 middle( rungs[ rung ].middle.x, rungs[ rung ].middle.y );
		const Vector2 reach = leftward * ( halfWidth * rungs[ rung ].width );
		const Vector2 left = middle + reach, right = middle - reach;
		const Real v = uv->lo.y + ( uv->hi.y - uv->lo.y ) * rungs[ rung ].row;
		if( rung > 0 )
		{
			// wound as drawImage's triangles are, the later rung being the upper one
			m_2DRender->Add_Tri( left, lastLeft, right, Vector2( leftU, v ), Vector2( leftU, lastV ), Vector2( rightU, v ), color );
			m_2DRender->Add_Tri( lastRight, right, lastLeft, Vector2( rightU, lastV ), Vector2( rightU, v ), Vector2( leftU, lastV ), color );
		}
		lastLeft = left;
		lastRight = right;
		lastV = v;
	}

	finish2D();

	if( additive )
		m_2DRender->Enable_Alpha( true );

}  // end drawImageRibbon

// W3DDisplay::drawImageTriangles =============================================
void W3DDisplay::drawImageTriangles( const Image *image, const std::vector< ImageCorner > &corners, DrawImageMode mode )
{
	if( corners.empty() )
		return;
	if( isRecording() ) { record( [=]() { drawImageTriangles( image, corners, mode ); } ); return; }

	if( setup2D( image, mode == DRAW_IMAGE_ALPHA ) )
	{
		m_2DRender->Enable_Texturing( image != NULL );
		if( mode == DRAW_IMAGE_ADDITIVE )
			m_2DRender->Enable_Additive( true );
		else if( mode == DRAW_IMAGE_GRAYSCALE )
			m_2DRender->Enable_Grayscale( true );
		if( image && BitTest( image->getStatus(), IMAGE_STATUS_RAW_TEXTURE ) )
			m_2DRender->Set_Texture( (TextureClass *)(image->getRawTextureData()) );
		else if( image )
			m_2DRender->Set_Texture( image->getFilename().str() );
	}

	enum { CORNERS = 3 };
	const Vector2 origin = image ? Vector2( image->getUV()->lo.x, image->getUV()->lo.y ) : Vector2( 0.0f, 0.0f );
	const Vector2 reach = image ? Vector2( image->getUV()->hi.x, image->getUV()->hi.y ) - origin : Vector2( 1.0f, 1.0f );
	const Bool isTurned = image && BitTest( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE );
	for( size_t first = 0; first + CORNERS <= corners.size(); first += CORNERS )
	{
		Vector2 place[ CORNERS ], texel[ CORNERS ];
		unsigned long color[ CORNERS ];
		for( Int each = 0; each < CORNERS; ++each )
		{
			const ImageCorner &corner = corners[ first + each ];
			place[ each ].Set( corner.x, corner.y );
			if( isTurned )
				texel[ each ].Set( origin.X + ( 1.0f - corner.v ) * reach.X, origin.Y + corner.u * reach.Y );
			else
				texel[ each ].Set( origin.X + corner.u * reach.X, origin.Y + corner.v * reach.Y );
			color[ each ] = corner.color;
		}
		// the renderer culls what runs clockwise on the screen
		const Vector2 along = place[ 1 ] - place[ 0 ], down = place[ 2 ] - place[ 0 ];
		if( along.X * down.Y - along.Y * down.X > 0.0f )
		{
			std::swap( place[ 1 ], place[ 2 ] );
			std::swap( texel[ 1 ], texel[ 2 ] );
			std::swap( color[ 1 ], color[ 2 ] );
		}
		m_2DRender->Add_Tri( place, texel, color );
	}

	finish2D();

	if( mode == DRAW_IMAGE_GRAYSCALE )
		m_2DRender->Enable_Grayscale( false );
	else if( mode == DRAW_IMAGE_ADDITIVE )
		m_2DRender->Enable_Alpha( true );

}  // end drawImageTriangles

// W3DDisplay::makeTextRing ===================================================
void W3DDisplay::makeTextRing( const AsciiString &texture, const UnicodeString &text )
{
	enum { POINTS = 40, SIDE = 512, ALPHA_SHIFT = 12, FULL_ALPHA = 15 };		// a letter's pixels are A4R4G4B4
	AsciiString file = texture;
	file.concat( ".tga" );
	file.toLower();
	HashTemplateClass< StringClass, TextureClass * > &textures = WW3DAssetManager::Get_Instance()->Texture_Hash();
	if( TheGlobalData->m_headless || TheGlobalData->m_noRenderDevice || textures.Get( file.str() ) )
		return;

	FontCharsClass *font = static_cast< FontCharsClass * >( TheFontLibrary->getFont( TheInGameUI->getDrawableCaptionFontName(), POINTS, TRUE )->fontData );
	std::vector< WideChar > drawable( text.getLength() + 1 );
	ArabicText::prepare( text.str(), &drawable[ 0 ], (int)drawable.size() );		// joined, and in the order it is drawn
	UnicodeString words( &drawable[ 0 ] );
	words.concat( u"  \x2022  " );
	Int wide = 0, widest = 0;
	for( Int each = 0; each < words.getLength(); ++each )
	{
		wide += font->Get_Char_Spacing( words.getCharAt( each ) );
		widest = max( widest, font->Get_Char_Width( words.getCharAt( each ) ) );
	}
	const Int tall = font->Get_Char_Height(), stride = wide + widest;
	std::vector< uint16 > letters( stride * tall );
	for( Int each = 0, x = 0; each < words.getLength(); ++each )
	{
		const WideChar letter = words.getCharAt( each );
		if( letter != u' ' )
			font->Blit_Char( letter, &letters[ 0 ], stride * sizeof( uint16 ), x, 0 );
		x += font->Get_Char_Spacing( letter );
	}
	std::vector< UnsignedByte > strip( wide * tall ), ring( SIDE * SIDE );
	for( Int y = 0; y < tall; ++y )
		for( Int x = 0; x < wide; ++x )
			strip[ y * wide + x ] = ( letters[ y * stride + x ] >> ALPHA_SHIFT ) * 255 / FULL_ALPHA;
	TextRing::bend( &strip[ 0 ], wide, tall, SIDE, &ring[ 0 ] );

	// ponytail: one level, which shimmers a little from far out; a chain of them if anybody sees it.
	// The one reference it is made with is the asset manager's, as with the laser's glow (W3DLaserDraw.cpp).
	TextureClass *made = MSGNEW("TextureClass") TextureClass( SIDE, SIDE, WW3D_FORMAT_A8R8G8B8, MIP_LEVELS_1 );
	SurfaceClass *surface = made->Get_Surface_Level();
	Int pitch;
	UnsignedByte *pixels = (UnsignedByte *)surface->Lock( &pitch );
	for( Int y = 0; y < SIDE; ++y )
		for( Int x = 0; x < SIDE; ++x )
			( (UnsignedInt *)( pixels + y * pitch ) )[ x ] = (UnsignedInt)ring[ y * SIDE + x ] << 24 | 0x00FFFFFF;
	surface->Unlock();
	REF_PTR_RELEASE( surface );
	made->Get_Filter().Set_U_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	made->Get_Filter().Set_V_Addr_Mode( TextureFilterClass::TEXTURE_ADDRESS_CLAMP );
	made->Set_Texture_Name( file.str() );
	textures.Insert( made->Get_Texture_Name(), made );
}

//============================================================================
// W3DDisplay::createVideoBuffer
//============================================================================

VideoBuffer*	W3DDisplay::createVideoBuffer( void )
{
	VideoBuffer::Type format = VideoBuffer::TYPE_UNKNOWN;

	/// @todo query video player for supported formats - we assume bink formats here

	// first try to use the native format

	WW3DFormat displayFormat = DX8Wrapper::getBackBufferFormat();

	if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( displayFormat ))
	{
		format = W3DVideoBuffer::W3DFormatToType( displayFormat );
	}

	if ( format == VideoBuffer::TYPE_UNKNOWN )
	{
		if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_X8R8G8B8 ))
		{
			format = VideoBuffer::TYPE_X8R8G8B8;
		}
		else if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_R8G8B8 ))
		{
			format = VideoBuffer::TYPE_R8G8B8;
		}
		else if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_R5G6B5 ))
		{
			format = VideoBuffer::TYPE_R5G6B5;
		}
		else if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_X1R5G5B5 ))
		{
			format = VideoBuffer::TYPE_X1R5G5B5;
		}
		else
		{
			// card does not support any of the formats we need
			return NULL;
		}
	}
	// on low mem machines, render every video in 16bit except for the EA Logo movie.
	// The low-memory half of that test is commented out right there, so this fires on
	// every machine - and it used to fire even when the device had just told us it does
	// not support R5G6B5, handing the video player a format it cannot create.
	if( !TheGlobalData->m_playIntro//&& TheGameLODManager && (!TheGameLODManager->didMemPass() || W3DShaderManager::getChipset() == DC_GEFORCE2))
			&& DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_R5G6B5 ) )
		format = VideoBuffer::TYPE_R5G6B5;

	W3DVideoBuffer *buffer = NEW W3DVideoBuffer( format );

	return buffer;
}


// W3DDisplay::drawBackdropBlur ===============================================
/** The menu backdrop, on Direct3D 11 alone.  The batch goes down first, so what the 2D calls drew
	* before this is in the blur and nothing they drew lands on top of it afterwards. */
//=============================================================================
Bool W3DDisplay::drawBackdropBlur( Int startX, Int startY, Int endX, Int endY )
{
	// UI-STYLE.md's backdrop: radius 14 at 1080, the backend scaling it with the screen's height
	static const Real MENU_BACKDROP_BLUR_RADIUS = 14.0f;

	if( isRecording() ) { record( [=]() { drawBackdropBlur( startX, startY, endX, endY ); } ); return FALSE; }
	if( endX > startX && endY > startY )
		flush2D();
	return Direct3D11_Draw_Backdrop( startX, startY, endX, endY, MENU_BACKDROP_BLUR_RADIUS ) ? TRUE : FALSE;

}  // end drawBackdropBlur

void W3DDisplay::staleBackdrop( void )
{
	if( isRecording() ) { record( [=]() { staleBackdrop(); } ); return; }
	Direct3D11_Stale_Backdrop();
}

Bool W3DDisplay::hasPhotoEffects( void ) const
{
	return Direct3D11_Is_Active() ? TRUE : FALSE;
}

//============================================================================
// W3DDisplay::drawVideoBuffer
//============================================================================

void W3DDisplay::drawVideoBuffer( VideoBuffer *buffer, Int startX, Int startY, Int endX, Int endY )
{
	if( isRecording() ) { record( [=]() { drawVideoBuffer( buffer, startX, startY, endX, endY ); } ); return; }
	W3DVideoBuffer *vbuffer = (W3DVideoBuffer*) buffer;

	setup2D( NULL, FALSE );
	m_2DRender->Enable_Texturing( TRUE );
	m_2DRender->Set_Texture( vbuffer->texture() );
	m_2DRender->Add_Quad( RectClass( startX, startY, endX, endY ),
												vbuffer->Rect( 0, 0, 1, 1) );
	finish2D();

}

// W3DDisplay::setClipRegion ============================================
/** Set the clipping region for images.
  @todo: Make this work for all primitives, not just drawImage. */
//=============================================================================
void W3DDisplay::setClipRegion( IRegion2D *region )
{
	if( isRecording() ) { const IRegion2D at = *region; record( [=]() { IRegion2D copy = at; setClipRegion( &copy ); } ); return; }
		// assign new region
		m_clipRegion = *region;
		m_isClippedEnabled = TRUE;

}  // end setClipRegion

//=============================================================================
/* we don't really need to override this call, since we will soon be called to
	update every shroud cell explicitly...
*/
void W3DDisplay::clearShroud()
{
	// nothing
}

//=============================================================================
void W3DDisplay::setBorderShroudLevel(UnsignedByte level)
{
	// LOGIC-THREAD.md M6: what a tick pushes here waits for the end of it, in order
	LOGIC_AFTER_TICK( [=]() { setBorderShroudLevel( level ); } );
	LOGIC_CENSUS( CENSUS_DISPLAY );
	if (TheTerrainRenderObject && TheTerrainRenderObject->getShroud())
	{
		TheTerrainRenderObject->getShroud()->setBorderShroudLevel((W3DShroudLevel)level);
	}
}

//=============================================================================
void W3DDisplay::setShroudLevel( Int x, Int y, CellShroudStatus setting )
{
	LOGIC_AFTER_TICK( [=]() { setShroudLevel( x, y, setting ); } );
	LOGIC_CENSUS( CENSUS_DISPLAY );
	if (TheTerrainRenderObject && TheTerrainRenderObject->getShroud())
	{
		#ifdef INTENSE_DEBUG
		TheTerrainRenderObject->getShroud()->setShroudFilter(false);
		#endif
		// the Apocalypse fog ring hides what is in it like shroud but draws as a thin fog, the ground
		// showing through it: it is shroud nobody can lift, not ground nobody has seen
		// and where the next wave gathers it heats up, brighter red: the gates' warning
		// and over a gathering horde it glows: the thicker the dead stand, the brighter its red
		if( setting == CELLSHROUD_SHROUDED && ThePartitionManager && ThePartitionManager->isCellAlwaysShrouded(x, y) )
		{
			const Int thin = TheApocalypseDirector->isWarnedCell(x, y)
				? (Int)APOCALYPSE_WARN_GLOW : (Int)TheGlobalData->m_fogAlpha + (255 - (Int)TheGlobalData->m_fogAlpha) / 4;
			const Int heat = Apocalypse_heatAt( x, y );
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)( thin + ( APOCALYPSE_HEAT_GLOW - thin ) * heat / 255 ));
		}
		else if( setting == CELLSHROUD_SHROUDED )
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_shroudAlpha );
		else if( setting == CELLSHROUD_FOGGED )
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_fogAlpha );///< @todo placeholder to get feedback on logic work while graphic side being decided
		else
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_clearAlpha );
		//Logic is saying shroud.  We can add alpha levels here in client if needed.  
		// W3DShroud is a 0-255 alpha byte.  Logic shroud is a double reference count.

		TheTerrainRenderObject->notifyShroudChanged();
	
	}
}

//=============================================================================
///Utility function to dump data into a .BMP file
static void CreateBMPFile(char *pszFile, char *image, Int width, Int height)
{
	// A 24-bit bottom-up .bmp written by hand, on every platform: the two headers are little-endian
	// fields, put a byte at a time.  Each row is padded to four bytes, as the format requires, and only
	// the image's own 3 * width * height bytes are read.  The Windows writer this replaces sized the image
	// (width + 7) / 8 * height * 24 bytes and wrote that many out of a 3 * width * height buffer: past its
	// end whenever the width is not a multiple of 8 (a 1366-wide screen), and with unpadded rows, so a
	// skewed picture, whenever it is not a multiple of 4 (port defect 18).  The image comes top row
	// first, the way the screen is read, and the file takes the bottom row first.
	FILE *fp = zh_fopen(pszFile, "wb");
	if (fp == NULL)
		return;
	const UnsignedInt rowBytes = 3 * (UnsignedInt)width;
	const UnsignedInt stride = (rowBytes + 3) & ~3u;
	const UnsignedInt imageBytes = stride * (UnsignedInt)height;
	unsigned char header[54];
	memset(header, 0, sizeof(header));
	struct Put
	{
		static void u16(unsigned char *at, UnsignedInt v) { at[0] = (unsigned char)v; at[1] = (unsigned char)(v >> 8); }
		static void u32(unsigned char *at, UnsignedInt v) { u16(at, v & 0xFFFF); u16(at + 2, v >> 16); }
	};
	Put::u16(header + 0, 0x4d42);			// "BM"
	Put::u32(header + 2, 54 + imageBytes);	// the file's size
	Put::u32(header + 10, 54);				// where the pixels start
	Put::u32(header + 14, 40);				// the info header's size
	Put::u32(header + 18, (UnsignedInt)width);
	Put::u32(header + 22, (UnsignedInt)height);
	Put::u16(header + 26, 1);				// planes
	Put::u16(header + 28, 24);				// bits per pixel
	Put::u32(header + 34, imageBytes);
	fwrite(header, 1, sizeof(header), fp);
	static const unsigned char pad[3] = { 0, 0, 0 };
	for (Int row = height - 1; row >= 0; --row) {
		fwrite(image + row * rowBytes, 1, rowBytes, fp);
		fwrite(pad, 1, stride - rowBytes, fp);
	}
	fclose(fp);
}

// The back buffer (32-bit, not multisampled) copied into *copy, a system-memory surface kept from
// call to call and made again when the size or the format changes.  The copy may still be on its
// way when this returns: locking *copy is what waits for it.  FALSE when the back buffer could not
// be read.  Taken at the end of draw(), before Present: the front-buffer path is a desktop
// capture, and a window presented through a DXGI flip swap chain is one that desktop captures do
// not see - the old code saved black.
static Bool copyBackBuffer(IDirect3DSurface9 **copy)
{
	IDirect3DDevice9 *dev = DX8Wrapper::_Get_D3D_Device();
	IDirect3DSurface9 *bb = NULL;
	if (dev == NULL || Render_Failed(dev->GetBackBuffer(PRIMARY_SWAP_CHAIN, 0, D3DBACKBUFFER_TYPE_MONO, &bb)) || bb == NULL)
		return FALSE;

	D3DSURFACE_DESC desc;
	bb->GetDesc(&desc);
	Bool copied = FALSE;
	if (desc.Format == D3DFMT_X8R8G8B8 || desc.Format == D3DFMT_A8R8G8B8)
	{
		// GetRenderTargetData refuses a multisampled source, and with -msaa or the options menu's
		// anti-aliasing set the back buffer is exactly that.  StretchRect between two render
		// targets of the same size is D3D9's resolve, so the samples are averaged down into a
		// plain target first and the readback comes off that.  Miss this and the caller falls
		// through to the front-buffer path, which photographs the desktop: whatever window happens
		// to sit over the game ends up in the screenshot, and nothing says so.
		IDirect3DSurface9 *resolved = NULL;
		IDirect3DSurface9 *source = bb;
		if (desc.MultiSampleType != D3DMULTISAMPLE_NONE
			&& Render_Succeeded(dev->CreateRenderTarget(desc.Width, desc.Height, desc.Format,
					D3DMULTISAMPLE_NONE, 0, FALSE, &resolved, NULL))
			&& Render_Succeeded(dev->StretchRect(bb, NULL, resolved, NULL, D3DTEXF_NONE)))
		{
			source = resolved;
		}

		if (Render_Succeeded(source->GetDesc(&desc)) && desc.MultiSampleType == D3DMULTISAMPLE_NONE)
		{
			if (*copy != NULL)
			{
				D3DSURFACE_DESC held;
				(*copy)->GetDesc(&held);
				if (held.Width != desc.Width || held.Height != desc.Height || held.Format != desc.Format)
				{
					(*copy)->Release();
					*copy = NULL;
				}
			}
			if (*copy == NULL && Render_Failed(dev->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format,
					D3DPOOL_SYSTEMMEM, copy, NULL)))
				*copy = NULL;
			copied = *copy != NULL && Render_Succeeded(dev->GetRenderTargetData(source, *copy));
		}

		if (resolved != NULL)
			resolved->Release();
	}
	bb->Release();
	return copied;
}

// A system-memory copy of the back buffer, NULL when that is not possible.
static IDirect3DSurface9 *captureBackBuffer(void)
{
	IDirect3DSurface9 *copy = NULL;
	if (copyBackBuffer(&copy))
		return copy;
	if (copy != NULL)
		copy->Release();
	DEBUG_LOG(("takeScreenShot - the back buffer could not be read, falling back to a desktop capture\n"));
	return NULL;
}

///Save Screen Capture to a file - deferred to the end of the next rendered frame
void W3DDisplay::takeScreenShot(void)
{
	s_screenShotPending = TRUE;
}

Bool W3DDisplay_isScreenShotPending(void)
{
	return s_screenShotPending;
}

/** The frame being drawn, as blue-green-red bytes, top row first, width * 3 bytes a row, in a buffer
	* the caller deletes.  NULL when there was no picture to read, which is what a device that has gone
	* away gives.  Runs before End_Render, while the back buffers still hold it. */
static char *captureFrameRows(Int *rowsWidth, Int *rowsHeight)
{
	// With -dx11present the picture on the screen is the Direct3D 11 one, so that is what a
	// screenshot has to be: reading the D3D9 back buffer here would photograph a frame nobody saw
	// and quietly compare the old renderer against itself.  This runs before End_Render, while the
	// D3D11 back buffer still holds the frame.
	if (Direct3D11_Present_Is_Enabled())
	{
		unsigned captureWidth = 0;
		unsigned captureHeight = 0;
		unsigned capturePitch = 0;
		unsigned char *captured =
			Direct3D11_Capture_Back_Buffer(captureWidth, captureHeight, capturePitch);
		if (captured == NULL)
			return NULL;

		char *rows = NEW char[3*captureWidth*captureHeight];
		for (unsigned row = 0; row < captureHeight; row++)
		{
			const unsigned char *in = captured + row*capturePitch;
			char *out = rows + row*captureWidth*3;
			for (unsigned column = 0; column < captureWidth; column++)
			{
				out[column*3+0] = (char)in[column*4+0];
				out[column*3+1] = (char)in[column*4+1];
				out[column*3+2] = (char)in[column*4+2];
			}
		}
		Direct3D11_Release_Capture(captured);
		*rowsWidth = (Int)captureWidth;
		*rowsHeight = (Int)captureHeight;
		return rows;
	}

	RenderRect bounds;
	IDirect3DSurface9 *fb = captureBackBuffer();
	if (fb != NULL)
	{
		D3DSURFACE_DESC desc;
		fb->GetDesc(&desc);
#if defined(_WIN32)
		SetRect(&bounds, 0, 0, desc.Width, desc.Height);
#else
		bounds.left = 0;
		bounds.top = 0;
		bounds.right = (Int)desc.Width;
		bounds.bottom = (Int)desc.Height;
#endif
	}
	else
	{
#if defined(_WIN32)
		// Lock front buffer and copy
		fb=DX8Wrapper::_Get_DX8_Front_Buffer();

		RenderPoint point;
		GetClientRect(ApplicationHWnd,&bounds);
		point.x=bounds.left; point.y=bounds.top;
		ClientToScreen(ApplicationHWnd, &point);
		bounds.left=point.x; bounds.top=point.y;
		point.x=bounds.right; point.y=bounds.bottom;
		ClientToScreen(ApplicationHWnd, &point);
		bounds.right=point.x; bounds.bottom=point.y;
#else
		// The front buffer is a desktop capture, which only Windows has; the back buffer is all there is.
		bounds.left = bounds.top = bounds.right = bounds.bottom = 0;
#endif
	}

	// The front-buffer path above turns the window's client area into desktop coordinates, and a
	// window can hang off the edge of the desktop - ask for a 1600x1200 window on a 1080-tall
	// monitor and it does. Reading that rectangle walks off the end of the front buffer and faults
	// inside the copy loop below, which is a screenshot taking the game down. Clamp to the surface.
	{
		D3DSURFACE_DESC fbDesc;
		if (fb != NULL && Render_Succeeded(fb->GetDesc(&fbDesc)))
		{
			if (bounds.left < 0) bounds.left = 0;
			if (bounds.top < 0) bounds.top = 0;
			if (bounds.right > (Int)fbDesc.Width) bounds.right = (Int)fbDesc.Width;
			if (bounds.bottom > (Int)fbDesc.Height) bounds.bottom = (Int)fbDesc.Height;
		}

		if (fb == NULL || bounds.right <= bounds.left || bounds.bottom <= bounds.top)
		{
			if (fb != NULL)
				fb->Release();
			return NULL;		// nothing to save; better than a fault
		}
	}

	D3DLOCKED_RECT lrect;

	DX8_ErrorCode(fb->LockRect(&lrect,&bounds,D3DLOCK_READONLY));

	unsigned int x,y,index,index2,width,height;

	width=bounds.right-bounds.left;
	height=bounds.bottom-bounds.top;

	char *image=NEW char[3*width*height];
	//bmp is same byte order
	for (y=0; y<height; y++)
	{
		for (x=0; x<width; x++)
		{
			// index for image
			index=3*(x+y*width);
			// index for fb
			index2=y*lrect.Pitch+4*x;

			image[index]=*((char *) lrect.pBits + index2+0);
			image[index+1]=*((char *) lrect.pBits + index2+1);
			image[index+2]=*((char *) lrect.pBits + index2+2);
		}
	}

	fb->Release();

	*rowsWidth = (Int)width;
	*rowsHeight = (Int)height;
	return image;
}

/** Write the frame being drawn to pathname.  FALSE when there was no picture to read. */
static Bool writeFrameBMP(char *pathname)
{
	Int width = 0;
	Int height = 0;
	char *image = captureFrameRows(&width, &height);
	if (image == NULL)
		return FALSE;
	CreateBMPFile(pathname, image, width, height);
	delete [] image;
	return TRUE;
}

static void saveScreenShot(void)
{
	char leafname[256];
	char pathname[1024];

	static int frame_number = 1;

	Bool done = false;
	while (!done) {
#ifdef CAPTURE_TO_TARGA
		snprintf( leafname, ARRAY_SIZE(leafname), "%s%.3d.tga", "sshot", frame_number++);
#else
		snprintf( leafname, ARRAY_SIZE(leafname), "%s%.3d.bmp", "sshot", frame_number++);
#endif
		strlcpy(pathname, TheGlobalData->getPath_UserData().str(), ARRAY_SIZE(pathname));
		strlcat(pathname, leafname, ARRAY_SIZE(pathname));
		if (access( pathname, 0 ) == -1)
			done = true;
	}

	if (!writeFrameBMP(pathname))
		return;

	// a -cinema list takes its shots back to back, and the note stays up for seconds, so with the
	// HUD on every shot after the first carried the one before it in its picture
	if (!TheGlobalData->m_cinemaScript.isEmpty())
		return;
	// nor under -control, whose scripts shoot the HUD over and over and want its message rows clear
	if (TheGlobalData->m_controlPort != 0)
		return;

	UnicodeString ufileName;
	ufileName.translate(leafname);
	TheInGameUI->message(TheGameText->fetch("GUI:ScreenCapture"), ufileName.str());
}

//=============================================================================
// -video <from> <to> [name]: one picture per logic frame across the range, piped raw into ffmpeg for
// Videos\<name>.mp4 (numbered .bmp files under Videos\<name>\ where there is no ffmpeg).  GameEngine runs
// one logic frame a pass over the range, so a picture is a logic frame and a second of video is
// LOGICFRAMES_PER_SECOND of them.  -recordfps at twice the logic's rate draws each frame twice before the
// next one runs, and a second is twice as many pictures; a picture is numbered by its logic frame times the pictures a
// frame plus which of them it is.
//=============================================================================
static const char VIDEO_FRAME_PATTERN[] = "frame%06d.bmp";
static const char VIDEO_ENCODER[] = "ffmpeg.exe";

static Int videoFramesPerSecond(void)
{
	return GameEngine_videoFramesPerSecond();
}

static Bool s_videoStarted = FALSE;
static Bool s_videoFinished = FALSE;
static UnsignedInt s_videoLastPicture = 0;
static Int s_videoFramesWritten = 0;
static Int s_videoFramesMissed = 0;
static Int s_videoFramesRepeated = 0;
static Int s_videoFillsOwed = 0;		///< pictures skipped since the last one copied, for the next to fill
static char s_videoDirectory[_MAX_PATH];
/* Every picture of the recording is copied off the GPU into a slot of the record its frame is drawn
	 into, and read back a frame later while the next frame is drawn into the other record: reading the
	 copy as soon as it is asked for waits for the GPU to finish the frame.  -directorrecord's corner
	 window is drawn before the main picture on the same logic frame and has a slot of its own; the
	 record keeps where the window lay when the main picture was drawn, which is what its picture
	 shows. */
enum { VIDEO_RECORDS = 2 };
enum { VIDEO_PIXEL_BYTES = 4 };		// blue, green, red and a byte nothing reads
static_assert(VIDEO_RECORDS * OBSERVER_DRAWN_PANES <= DX11_FRAME_COPY_SLOTS,
	"the main picture and the window of both records have a Direct3D 11 slot");
struct VideoRecord
{
	Bool pending;			///< the main picture's copy is made and the frame is still to be written
	UnsignedInt picture;
	Int fills;				///< pictures skipped in front of this one, which it is written in place of too
	Bool paneCopied[OBSERVER_DRAWN_PANES];
	UnsignedInt panePicture[OBSERVER_DRAWN_PANES];
	IRegion2D window;		///< where the corner window's picture lay when the main picture was drawn, empty for none
	std::vector<IRegion2D> broadcast;
};
static VideoRecord s_videoRecords[VIDEO_RECORDS];
static Int s_videoDrawingRecord = 0;
static IDirect3DSurface9 *s_videoSystemCopies[VIDEO_RECORDS * OBSERVER_DRAWN_PANES] = { NULL };
static std::vector<UnsignedByte> s_videoJoined;
static std::vector<IRegion2D> s_videoRowKept;
#if defined(_WIN32)
/* A recording writes no frames to disk: they go down a pipe into ffmpeg as they are drawn.  A whole
	 match of 1080p bitmaps needs tens of gigabytes, and -video writing a 1440p bitmap a picture to the
	 disk and reading them all back at the end cost 0.85 s a picture against a 26 ms draw.  A thread of
	 its own writes the pipe, so the draw waits on the encoder only once VIDEO_QUEUED_FRAMES pictures are
	 waiting for it.  With no ffmpeg -directorrecord records nothing and quits, and -video falls back to
	 numbered bitmaps it leaves where they are. */
static Bool s_videoPipeTried = FALSE;
static HANDLE s_videoPipe = NULL;
static HANDLE s_videoEncoder = NULL;
static Int s_videoPipeWidth = 0;
static Int s_videoPipeHeight = 0;
enum { VIDEO_QUEUED_FRAMES = 8 };
static std::vector<UnsignedByte> s_videoQueue[VIDEO_QUEUED_FRAMES];
static Int s_videoQueueHead = 0;			///< the oldest picture still to go down the pipe
static Int s_videoQueueCount = 0;
static Bool s_videoQueueClosed = FALSE;	///< the recording is over: the writer empties the queue and stops
static Bool s_videoPipeBroken = FALSE;		///< ffmpeg stopped taking pictures
static std::mutex s_videoQueueLock;
static std::condition_variable s_videoQueueChanged;
static HANDLE s_videoWriter = NULL;

// the directory with its trailing backslash taken off is the movie's own name
static void buildVideoMoviePath(char *moviePath, size_t size)
{
	strlcpy(moviePath, s_videoDirectory, size);
	moviePath[strlen(moviePath) - 1] = '\0';
	strlcat(moviePath, ".mp4", size);
}

// ffmpeg.exe beside generals.exe first, then off the PATH.  FALSE when neither has one
static Bool findVideoEncoder(char *encoderPath, DWORD size)
{
	const DWORD length = GetModuleFileNameA(NULL, encoderPath, size);
	char *slash = strrchr(encoderPath, '\\');
	if (length > 0 && length < size && slash != NULL)
	{
		slash[1] = '\0';
		strlcat(encoderPath, VIDEO_ENCODER, size);
		if (GetFileAttributesA(encoderPath) != INVALID_FILE_ATTRIBUTES)
			return TRUE;
	}
	return SearchPathA(NULL, VIDEO_ENCODER, NULL, size, encoderPath, NULL) != 0;
}
#endif

static void buildVideoFramePath(char *pathname, size_t size, Int index)
{
	char leafname[32];
	snprintf(leafname, ARRAY_SIZE(leafname), VIDEO_FRAME_PATTERN, index);
	strlcpy(pathname, s_videoDirectory, size);
	strlcat(pathname, leafname, size);
}

// frames are numbered from 0 without a gap, so the first name that is not there is the end of them
static void deleteVideoFrames(void)
{
	char pathname[_MAX_PATH];
	for (Int index = 0; ; ++index)
	{
		buildVideoFramePath(pathname, ARRAY_SIZE(pathname), index);
#if defined(_WIN32)
		if (!DeleteFileA(pathname))
			return;
#else
		if (zh_remove(pathname) != 0)
			return;
#endif
	}
}

static void writeVideoRecord(Int recordIndex);

static void releaseFrameCopies(void)
{
	Direct3D11_Release_Frame_Copies();
	for (Int slot = 0; slot < VIDEO_RECORDS * OBSERVER_DRAWN_PANES; ++slot)
	{
		if (s_videoSystemCopies[slot] != NULL)
			s_videoSystemCopies[slot]->Release();
		s_videoSystemCopies[slot] = NULL;
	}
}

static void finishVideo(void)
{
	if (!s_videoStarted || s_videoFinished)
	{
		// a recording that never started, or stopped for want of ffmpeg, can still hold copies
		releaseFrameCopies();
		return;
	}
	s_videoFinished = TRUE;

	// the last frame drawn is still waiting on its copy, and stands in for any picture skipped after it
	s_videoRecords[1 - s_videoDrawingRecord].fills += s_videoFillsOwed;
	s_videoFillsOwed = 0;
	writeVideoRecord(1 - s_videoDrawingRecord);
	DEBUG_LOG(("VIDEO: %d frames written to %s at %d a second, %d pictures went by unrecorded, %d of them filled by a picture beside them\n",
		s_videoFramesWritten, s_videoDirectory, videoFramesPerSecond(), s_videoFramesMissed, s_videoFramesRepeated));
	releaseFrameCopies();
	std::vector<UnsignedByte>().swap(s_videoJoined);

#if defined(_WIN32)
	// the end of the pipe is the end of the stream: ffmpeg finishes the movie and exits
	if (s_videoEncoder != NULL)
	{
		{
			std::lock_guard<std::mutex> lock(s_videoQueueLock);
			s_videoQueueClosed = TRUE;
		}
		s_videoQueueChanged.notify_all();
		WaitForSingleObject(s_videoWriter, INFINITE);
		CloseHandle(s_videoWriter);
		s_videoWriter = NULL;
		for (Int index = 0; index < VIDEO_QUEUED_FRAMES; ++index)
			std::vector<UnsignedByte>().swap(s_videoQueue[index]);
		CloseHandle(s_videoPipe);
		s_videoPipe = NULL;
		WaitForSingleObject(s_videoEncoder, INFINITE);
		DWORD pipedExitCode = 0;
		GetExitCodeProcess(s_videoEncoder, &pipedExitCode);
		CloseHandle(s_videoEncoder);
		s_videoEncoder = NULL;
		RemoveDirectoryA(s_videoDirectory);

		char pipedMoviePath[_MAX_PATH];
		buildVideoMoviePath(pipedMoviePath, ARRAY_SIZE(pipedMoviePath));
		if (pipedExitCode != 0)
			DEBUG_LOG(("VIDEO: %s exited with %u, so %s may be short or missing\n",
				VIDEO_ENCODER, (unsigned)pipedExitCode, pipedMoviePath));
		else
			DEBUG_LOG(("VIDEO: wrote %s\n", pipedMoviePath));
		return;
	}
#endif

	if (s_videoFramesWritten == 0)
		return;

	// No ffmpeg was there to pipe into, so the frames stay, and this is how to make the movie.
	DEBUG_LOG(("VIDEO: encode with: ffmpeg -framerate %d -i \"%s%s\" -c:v libx264 -pix_fmt yuv420p out.mp4\n",
		videoFramesPerSecond(), s_videoDirectory, VIDEO_FRAME_PATTERN));
}

/** A -video range is being recorded and this logic frame is inside it. */
static Bool videoRecordingFrame(void)
{
	if (TheGlobalData->m_videoEndFrame <= 0 || s_videoFinished || TheGameLogic == NULL
			|| !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return FALSE;
	if (TheObserverCamera.isReplaying())
		return GameEngine_isVideoFrame();
	const UnsignedInt frame = TheGameLogic->getFrame();
	return frame >= (UnsignedInt)TheGlobalData->m_videoStartFrame && frame <= (UnsignedInt)TheGlobalData->m_videoEndFrame;
}

#if defined(_WIN32)
/** -video is footage for an edit, so it is encoded close to lossless: on NVIDIA's encoder where the card
	* has one, which costs the machine next to nothing, and on x264 everywhere else.  -directorrecord's
	* whole match keeps x264 at a size a match can be kept at.  The probe opens the encoder with these
	* very arguments, so a card or an ffmpeg that refuses one of them falls back here and not after the
	* first picture has gone down the pipe. */
static const char *videoCodecArguments(const char *encoderPath)
{
	static const char NVENC[] = "-c:v h264_nvenc -preset p5 -tune hq -profile:v high -rc vbr -cq 17 -b:v 0";
	static const char X264[] = "-c:v libx264 -preset fast -crf 16";
	if (TheGlobalData->m_directorRecord)
		return "-c:v libx264 -crf 18";

	char commandLine[2 * _MAX_PATH];
	snprintf(commandLine, ARRAY_SIZE(commandLine),
		"\"%s\" -hide_banner -loglevel quiet -nostdin -f lavfi -i nullsrc=s=256x256 -frames:v 1 %s "
		"-pix_fmt yuv420p -f null -", encoderPath, NVENC);
	STARTUPINFOA startup;
	memset(&startup, 0, sizeof(startup));
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process;
	if (!CreateProcessA(encoderPath, commandLine, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL,
			&startup, &process))
		return X264;
	WaitForSingleObject(process.hProcess, INFINITE);
	DWORD exitCode = 1;
	GetExitCodeProcess(process.hProcess, &exitCode);
	CloseHandle(process.hThread);
	CloseHandle(process.hProcess);
	return exitCode == 0 ? NVENC : X264;
}

/** The pipe's writer: every queued picture down to ffmpeg in turn, until the queue is closed and empty
	* or ffmpeg stops taking them. */
static DWORD WINAPI writeVideoQueue(LPVOID)
{
	std::unique_lock<std::mutex> lock(s_videoQueueLock);
	for (;;)
	{
		s_videoQueueChanged.wait(lock, [] { return s_videoQueueCount > 0 || s_videoQueueClosed; });
		if (s_videoQueueCount == 0)
			return 0;
		const std::vector<UnsignedByte> &frame = s_videoQueue[s_videoQueueHead];
		lock.unlock();
		DWORD written = 0;
		const Bool wrote = WriteFile(s_videoPipe, &frame[0], (DWORD)frame.size(), &written, NULL)
			&& written == frame.size();
		const DWORD error = GetLastError();
		lock.lock();
		if (!wrote)
		{
			DEBUG_LOG(("VIDEO: %s stopped taking frames (error %u)\n", VIDEO_ENCODER, (unsigned)error));
			s_videoPipeBroken = TRUE;
			s_videoQueueChanged.notify_all();
			return 0;
		}
		s_videoQueueHead = (s_videoQueueHead + 1) % VIDEO_QUEUED_FRAMES;
		--s_videoQueueCount;
		s_videoQueueChanged.notify_all();
	}
}

/** ffmpeg started with its stdin a pipe this end writes raw frames of this size into, and the thread
	* that writes them.  FALSE when there is no ffmpeg or it would not start. */
static Bool openVideoPipe(Int width, Int height)
{
	char encoderPath[_MAX_PATH];
	if (!findVideoEncoder(encoderPath, ARRAY_SIZE(encoderPath)))
	{
		DEBUG_LOG(("VIDEO: no %s beside the game or on the PATH\n", VIDEO_ENCODER));
		return FALSE;
	}
	const char *codec = videoCodecArguments(encoderPath);

	SECURITY_ATTRIBUTES inherited;
	memset(&inherited, 0, sizeof(inherited));
	inherited.nLength = sizeof(inherited);
	inherited.bInheritHandle = TRUE;
	HANDLE readEnd = NULL;
	HANDLE writeEnd = NULL;
	if (!CreatePipe(&readEnd, &writeEnd, &inherited, 0))
	{
		DEBUG_LOG(("VIDEO: no pipe to %s (error %u)\n", VIDEO_ENCODER, (unsigned)GetLastError()));
		return FALSE;
	}
	// ffmpeg holding the end written to as well would never see the stream end
	SetHandleInformation(writeEnd, HANDLE_FLAG_INHERIT, 0);

	char moviePath[_MAX_PATH];
	buildVideoMoviePath(moviePath, ARRAY_SIZE(moviePath));
	char commandLine[4 * _MAX_PATH];
	snprintf(commandLine, ARRAY_SIZE(commandLine),
		"\"%s\" -y -loglevel error -f rawvideo -pix_fmt bgr0 -s %dx%d -framerate %d -i - "
		"-vf pad=ceil(iw/2)*2:ceil(ih/2)*2 %s -pix_fmt yuv420p \"%s\"",
		encoderPath, width, height, videoFramesPerSecond(), codec, moviePath);

	STARTUPINFOA startup;
	memset(&startup, 0, sizeof(startup));
	startup.cb = sizeof(startup);
	startup.dwFlags = STARTF_USESTDHANDLES;
	startup.hStdInput = readEnd;
	PROCESS_INFORMATION process;
	const BOOL started = CreateProcessA(encoderPath, commandLine, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL,
		&startup, &process);
	CloseHandle(readEnd);
	if (!started)
	{
		CloseHandle(writeEnd);
		DEBUG_LOG(("VIDEO: %s would not start (error %u)\n",
			encoderPath, (unsigned)GetLastError()));
		return FALSE;
	}

	CloseHandle(process.hThread);
	s_videoPipe = writeEnd;
	s_videoEncoder = process.hProcess;
	s_videoPipeWidth = width;
	s_videoPipeHeight = height;
	s_videoWriter = CreateThread(NULL, 0, writeVideoQueue, NULL, 0, NULL);
	DEBUG_LOG(("VIDEO: %dx%d frames go straight into %s (%s) for %s\n", width, height, encoderPath, codec, moviePath));
	return TRUE;
}
#endif

static Int videoCopySlot(Int recordIndex, Int pane)
{
	return recordIndex * OBSERVER_DRAWN_PANES + pane;
}

/** Start copying the frame being drawn off the GPU into slot, without waiting for it.  FALSE when there
	* was no picture to copy, which is what a device that has gone away gives. */
static Bool queueFrameCopy(Int slot)
{
	if (Direct3D11_Present_Is_Enabled())
		return Direct3D11_Queue_Frame_Copy((unsigned)slot);
	return copyBackBuffer(&s_videoSystemCopies[slot]);
}

/** slot's copy, VIDEO_PIXEL_BYTES a pixel, top row first, until unmapFrameCopy; NULL when it cannot be read. */
static const UnsignedByte *mapFrameCopy(Int slot, Int *width, Int *height, Int *pitch)
{
	if (Direct3D11_Present_Is_Enabled())
	{
		unsigned mappedWidth = 0;
		unsigned mappedHeight = 0;
		unsigned mappedPitch = 0;
		const unsigned char *pixels = Direct3D11_Map_Frame_Copy((unsigned)slot, mappedWidth, mappedHeight, mappedPitch);
		*width = (Int)mappedWidth;
		*height = (Int)mappedHeight;
		*pitch = (Int)mappedPitch;
		return pixels;
	}
	IDirect3DSurface9 *copy = s_videoSystemCopies[slot];
	D3DLOCKED_RECT locked;
	if (copy == NULL || Render_Failed(copy->LockRect(&locked, NULL, D3DLOCK_READONLY)))
		return NULL;
	D3DSURFACE_DESC desc;
	copy->GetDesc(&desc);
	*width = (Int)desc.Width;
	*height = (Int)desc.Height;
	*pitch = (Int)locked.Pitch;
	return (const UnsignedByte *)locked.pBits;
}

static void unmapFrameCopy(Int slot)
{
	if (Direct3D11_Present_Is_Enabled())
		Direct3D11_Unmap_Frame_Copy((unsigned)slot);
	else
		s_videoSystemCopies[slot]->UnlockRect();
}

static bool keptLeftOf(const IRegion2D &first, const IRegion2D &second)
{
	return first.lo.x < second.lo.x;
}

/** The broadcast's rectangles on row y, which stay the main picture's, left to right. */
static void collectRowKept(const VideoRecord &record, Int y)
{
	s_videoRowKept.clear();
	for (size_t index = 0; index < record.broadcast.size(); ++index)
	{
		const IRegion2D &region = record.broadcast[index];
		if (y >= region.lo.y && y < region.hi.y && region.lo.x < region.hi.x)
			s_videoRowKept.push_back(region);
	}
	std::sort(s_videoRowKept.begin(), s_videoRowKept.end(), keptLeftOf);
}

/** -directorrecord's corner window: its camera's whole picture made OBSERVER_WINDOW_SCALE times smaller,
	* each pixel the mean of the block it covers, into the window's rectangle.  The plate round it is the
	* main picture's broadcast and already in the picture, and any broadcast rectangle over the window, a
	* banner, stays the main picture's.  A window picture not of this frame and size leaves the plate's dark inside. */
static void joinVideoWindow(const VideoRecord &record, Int recordIndex, UnsignedByte *joined, Int width, Int height)
{
	if (!record.paneCopied[OBSERVER_WINDOW_PANE] || record.panePicture[OBSERVER_WINDOW_PANE] != record.picture)
		return;
	const Int slot = videoCopySlot(recordIndex, OBSERVER_WINDOW_PANE);
	Int windowWidth = 0;
	Int windowHeight = 0;
	Int windowPitch = 0;
	const UnsignedByte *source = mapFrameCopy(slot, &windowWidth, &windowHeight, &windowPitch);
	if (source == NULL)
		return;
	if (windowWidth != width || windowHeight != height)
	{
		unmapFrameCopy(slot);
		return;
	}

	const IRegion2D &window = record.window;
	const Int scale = OBSERVER_WINDOW_SCALE;
	const Int y0 = max(window.lo.y, 0);
	const Int y1 = min(window.hi.y, height);
	const Int x0 = max(window.lo.x, 0);
	const Int x1 = min(window.hi.x, width);
	for (Int y = y0; y < y1; ++y)
	{
		collectRowKept(record, y);
		UnsignedByte *row = joined + (size_t)y * width * VIDEO_PIXEL_BYTES;
		const Int sy = (y - window.lo.y) * scale;
		for (Int x = x0; x < x1; ++x)
		{
			Bool kept = FALSE;
			for (size_t index = 0; index < s_videoRowKept.size() && !kept; ++index)
				kept = x >= s_videoRowKept[index].lo.x && x < s_videoRowKept[index].hi.x;
			if (kept)
				continue;
			const Int sx = (x - window.lo.x) * scale;
			UnsignedInt sum[3] = { 0, 0, 0 };
			for (Int by = 0; by < scale; ++by)
			{
				const UnsignedByte *block = source + (size_t)(sy + by) * windowPitch + (size_t)sx * VIDEO_PIXEL_BYTES;
				for (Int bx = 0; bx < scale; ++bx)
					for (Int channel = 0; channel < 3; ++channel)
						sum[channel] += block[bx * VIDEO_PIXEL_BYTES + channel];
			}
			UnsignedByte *pixel = row + (size_t)x * VIDEO_PIXEL_BYTES;
			for (Int channel = 0; channel < 3; ++channel)
				pixel[channel] = (UnsignedByte)(sum[channel] / (scale * scale));
		}
	}
	unmapFrameCopy(slot);
}

/** One picture of the recording, VIDEO_PIXEL_BYTES a pixel with no gap between rows, queued for ffmpeg's
	* pipe, or as the next numbered .bmp where there is no ffmpeg.  The picture is copied, so pixels may go
	* as soon as this returns. */
static Bool writeVideoFrame(const UnsignedByte *pixels, Int width, Int height)
{
#if defined(_WIN32)
	if (!s_videoPipeTried)
	{
		s_videoPipeTried = TRUE;
		openVideoPipe(width, height);
	}
	if (s_videoPipe != NULL)
	{
		// ffmpeg was told one size; a picture of another would shear every frame after it
		if (width != s_videoPipeWidth || height != s_videoPipeHeight)
			return FALSE;
		std::unique_lock<std::mutex> lock(s_videoQueueLock);
		s_videoQueueChanged.wait(lock, [] { return s_videoQueueCount < VIDEO_QUEUED_FRAMES || s_videoPipeBroken; });
		if (s_videoPipeBroken)
			return FALSE;
		// the writer reads only the pictures already counted, so the free one is filled without the lock
		std::vector<UnsignedByte> &frame = s_videoQueue[(s_videoQueueHead + s_videoQueueCount) % VIDEO_QUEUED_FRAMES];
		lock.unlock();
		frame.assign(pixels, pixels + (size_t)VIDEO_PIXEL_BYTES * width * height);
		lock.lock();
		++s_videoQueueCount;
		s_videoQueueChanged.notify_all();
		return TRUE;
	}
#endif
	// a whole match as bitmaps is tens of gigabytes, and one run filled a disk with 13 GB before it
	// was stopped, so without the encoder there is no recording at all
	if (TheGlobalData->m_directorRecord)
	{
		DEBUG_LOG(("VIDEO: -directorrecord records only through %s, beside the game or on the PATH; nothing recorded, quitting\n",
			VIDEO_ENCODER));
		s_videoFinished = TRUE;
#if defined(_WIN32)
		RemoveDirectoryA(s_videoDirectory);
#endif
		TheGameEngine->setQuitting(TRUE);
		return FALSE;
	}
	char pathname[_MAX_PATH];
	buildVideoFramePath(pathname, ARRAY_SIZE(pathname), s_videoFramesWritten);
	char *rows = NEW char[3 * width * height];
	for (Int pixel = 0; pixel < width * height; ++pixel)
		memcpy(rows + pixel * 3, pixels + pixel * VIDEO_PIXEL_BYTES, 3);
	CreateBMPFile(pathname, rows, width, height);
	delete [] rows;
	return TRUE;
}

/** The frame held in a record, the main picture with the corner window's taken into it, written out
	* once. */
static void writeVideoRecord(Int recordIndex)
{
	VideoRecord &record = s_videoRecords[recordIndex];
	if (!record.pending)
		return;
	record.pending = FALSE;

	const Int slot = videoCopySlot(recordIndex, 0);
	Int width = 0;
	Int height = 0;
	Int pitch = 0;
	const UnsignedByte *picture = mapFrameCopy(slot, &width, &height, &pitch);
	if (picture == NULL)
	{
		++s_videoFramesMissed;
		return;
	}

	const Int rowBytes = width * VIDEO_PIXEL_BYTES;
	const UnsignedByte *pixels = picture;
	const Bool window = record.window.hi.x > record.window.lo.x;
	if (window || pitch != rowBytes)
	{
		s_videoJoined.resize((size_t)rowBytes * height);
		for (Int y = 0; y < height; ++y)
			memcpy(&s_videoJoined[(size_t)y * rowBytes], picture + (size_t)y * pitch, rowBytes);
		if (window)
			joinVideoWindow(record, recordIndex, &s_videoJoined[0], width, height);
		pixels = &s_videoJoined[0];
	}

	/* The pictures skipped in front of this one get it in their place, so the film keeps one picture per
		 -recordfps tick and stays as long as the -wav beside it.  A RotR director film of 2026-12-21 lost
		 every other picture from its fifth minute on, and the cause did not show again in two reruns; the
		 film came out three minutes shorter than its sound. */
	for (Int fill = 0; fill < record.fills; ++fill)
	{
		if (writeVideoFrame(pixels, width, height))
		{
			++s_videoFramesWritten;
			++s_videoFramesRepeated;
		}
	}
	if (writeVideoFrame(pixels, width, height))
		++s_videoFramesWritten;
	else
		++s_videoFramesMissed;
	unmapFrameCopy(slot);
}

static void captureVideoFrame(void)
{
	if (TheGlobalData->m_videoEndFrame <= 0 || s_videoFinished || TheGameLogic == NULL
			|| !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;

	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < (UnsignedInt)TheGlobalData->m_videoStartFrame)
		return;

	if (frame > (UnsignedInt)TheGlobalData->m_videoEndFrame)
	{
		finishVideo();
		return;
	}
	// -directorreplays records its replays' frames alone, and the frames between them are no picture missed
	const Bool replaying = TheObserverCamera.isReplaying();
	if (replaying && !GameEngine_isVideoFrame())
		return;

	// a picture is a logic frame and which of its -recordfps pictures it is
	const UnsignedInt picture = frame * GameEngine_videoPictures() + GameEngine_videoPicture();

	// -directorrecord's corner window: kept for the main picture's draw, the last of this picture
	if (TheObserverCamera.isDrawingSecond())
	{
		const Int pane = TheObserverCamera.getDrawingPane();
		VideoRecord &drawing = s_videoRecords[s_videoDrawingRecord];
		drawing.paneCopied[pane] = queueFrameCopy(videoCopySlot(s_videoDrawingRecord, pane));
		drawing.panePicture[pane] = picture;
		return;
	}

	if (!s_videoStarted)
	{
		s_videoStarted = TRUE;
		snprintf(s_videoDirectory, ARRAY_SIZE(s_videoDirectory), "%sVideos\\",
			TheGlobalData->getPath_UserData().str());
#if defined(_WIN32)
		CreateDirectoryA(s_videoDirectory, NULL);
#else
		zh_mkdir(s_videoDirectory);
#endif
		strlcat(s_videoDirectory, TheGlobalData->m_videoName.str(), ARRAY_SIZE(s_videoDirectory));
		strlcat(s_videoDirectory, "\\", ARRAY_SIZE(s_videoDirectory));
#if defined(_WIN32)
		CreateDirectoryA(s_videoDirectory, NULL);
#else
		zh_mkdir(s_videoDirectory);
#endif

		// a directory left over from an earlier run would hand ffmpeg its tail as well
		deleteVideoFrames();
		DEBUG_LOG(("VIDEO: recording logic frames %d to %d into %s, the first picture on frame %d\n",
			TheGlobalData->m_videoStartFrame, TheGlobalData->m_videoEndFrame, s_videoDirectory, frame));
		// the files are numbered from the first picture taken, so a late first one moves every file after it
		// that many frames early; say so in the summary rather than leave the count short and silent
		if (!replaying)
			s_videoFramesMissed += picture - (UnsignedInt)TheGlobalData->m_videoStartFrame * GameEngine_videoPictures();
	}
	else if (picture <= s_videoLastPicture)
	{
		return;
	}
	else if (picture > s_videoLastPicture + 1 && !replaying)
	{
		s_videoFramesMissed += picture - s_videoLastPicture - 1;
		s_videoFillsOwed += picture - s_videoLastPicture - 1;
	}
	s_videoLastPicture = picture;

	const Int drawingIndex = s_videoDrawingRecord;
	VideoRecord &drawing = s_videoRecords[drawingIndex];
	if (!queueFrameCopy(videoCopySlot(drawingIndex, 0)))
	{
		++s_videoFramesMissed;
		if (!replaying)
			++s_videoFillsOwed;
		return;
	}
	drawing.pending = TRUE;
	drawing.picture = picture;
	drawing.fills = s_videoFillsOwed;
	s_videoFillsOwed = 0;
	drawing.window = TheObserverCamera.getWindowRect();
	drawing.broadcast = TheObserverCamera.getBroadcast();

	// the frame before this one is long drawn, so reading its copies waits on nothing
	s_videoDrawingRecord = 1 - drawingIndex;
	writeVideoRecord(s_videoDrawingRecord);
}

/** Start/Stop campturing an AVI movie*/
void W3DDisplay::toggleMovieCapture(void)
{
	WW3D::Toggle_Movie_Capture("Movie",30);
}


#if defined(_DEBUG) || defined(_INTERNAL)

static FILE *AssetDumpFile=NULL;

void dumpMeshAssets(MeshClass *mesh)
{
	if (mesh)
	{
		TextureClass *texture;
		//MaterialInfoClass	*material = mesh->Get_Material_Info();
		MeshModelClass *model=mesh->Get_Model();
		for (int stage=0;stage<MeshMatDescClass::MAX_TEX_STAGES;++stage)
		{
			for (int pass=0;pass<model->Get_Pass_Count();++pass) 
			{
				if (model->Has_Texture_Array(pass,stage))
				{
					for (int i=0;i<model->Get_Polygon_Count();++i)
					{
						if ((texture=model->Peek_Texture(i,pass,stage)) != NULL)
						{
							fprintf(AssetDumpFile,"\t%s\n",texture->Get_Texture_Name());
						}
					}
				}
				else
				{
					if ((texture=model->Peek_Single_Texture(pass,stage)) != NULL)
					{
						fprintf(AssetDumpFile,"\t%s\n",texture->Get_Texture_Name());
					}
				}
			}
		}
	}
}

void dumpHLODAssets(HLodClass *hlod)
{
	if (hlod)
	{
		//model composed of multiple meshes.
		for (Int i=0; i<hlod->Get_Num_Sub_Objects(); i++)
		{
			RenderObjClass *subObj=hlod->Get_Sub_Object(i);
			if (subObj->Class_ID() == RenderObjClass::CLASSID_HLOD)
				dumpHLODAssets((HLodClass *)subObj);
			else
			if (subObj->Class_ID() == RenderObjClass::CLASSID_MESH)
				dumpMeshAssets((MeshClass *)subObj);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/**  dump all used models/textures to a file.*/
//-------------------------------------------------------------------------------------------------
void W3DDisplay::dumpModelAssets(const char *path)
{
	if (m_3DScene)
	{	
		AssetDumpFile=fopen(path,"w");
		if (AssetDumpFile)
		{
			fprintf(AssetDumpFile,"Models and Textures used on %s:\n\n",TheGlobalData->m_mapName.str());
			SceneIterator *sceneIter = m_3DScene->Create_Iterator();
			sceneIter->First();
			while(!sceneIter->Is_Done())
			{
				RenderObjClass * robj = sceneIter->Current_Item();
				if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD)
				{	fprintf(AssetDumpFile,"%s.W3D:\n",robj->Get_Name());
					dumpHLODAssets((HLodClass *)robj);
				}
				else
				if (robj->Class_ID() == RenderObjClass::CLASSID_MESH)
				{	fprintf(AssetDumpFile,"%s.W3D:\n",robj->Get_Name());
					dumpMeshAssets((MeshClass *)robj);
				}
				sceneIter->Next();
			}
			m_3DScene->Destroy_Iterator(sceneIter);
			fclose(AssetDumpFile);
		}
	}
}
#endif	//only include above code in debug and internal
//-------------------------------------------------------------------------------------------------
/** Preload using the W3D asset manager the model referenced by the string parameter */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadModelAssets( AsciiString model )
{

	if( m_assetManager )
	{
		AsciiString nameWithExtension;

		nameWithExtension.format( "%s.w3d", model.str() );
		m_assetManager->Load_3D_Assets( nameWithExtension.str() );
		// a unit's states are several models: a picture between them, not only between units
		LoadScreen::pump();

	}  // end if

}  // end preloadModelAssets

//-------------------------------------------------------------------------------------------------
/** Preload using the W3D asset manager the texture referenced by the string parameter */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadTextureAssets( AsciiString texture )
{

	if( m_assetManager )
	{
		TextureClass *theTexture = m_assetManager->Get_Texture( texture.str() );
		theTexture->Release_Ref();//release reference
	}  // end if

}  // end preloadModelAssets

//-------------------------------------------------------------------------------------------------
/** The asset manager keeps the first TextureClass made under a name, and Render2D's Set_Texture
	* reuses it.  Preloaded with Get_Texture's defaults it had every mip level and went through the
	* Texture Quality reduction, so a 4096 wide bar painting was drawn at 2048 below the top setting.
	* Asked for the way Render2D asks, one level, which the loader never reduces. */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadImageTexture( AsciiString texture )
{
	if( m_assetManager )
	{
		TextureClass *theTexture = m_assetManager->Get_Texture( texture.str(), MIP_LEVELS_1 );
		theTexture->Release_Ref();
	}
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DDisplay::doSmartAssetPurgeAndPreload(const char* usageFileName)
{
	if (!m_assetManager || !usageFileName || !*usageFileName)
		return;

	DynamicVectorClass<StringClass> names(8000);

	// use TheFileSystem here so we can bigify these files
	File* f = TheFileSystem->openFile(usageFileName, File::READ | File::TEXT);
	if (f)
	{
		for (;;)
		{
			AsciiString tmp;
			if (f->scanString(tmp) == FALSE)
				break;

			// allow for comments in the file. Note that this doesn't allow for comments
			// with spaces! doh. oh well. better than nothing.
			if (tmp.str()[0] == ';')
				continue;

			names.Add(StringClass(tmp.str()));
		}
		f->close();
	}

	// just free everything if there's no exclusion list file (send in an empty list)
	m_assetManager->Free_Assets_With_Exclusion_List(names);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
#if defined(_DEBUG) || defined(_INTERNAL)
void W3DDisplay::dumpAssetUsage(const char* mapname)
{
	if (!m_assetManager || !mapname || !*mapname)
		return;

	DynamicVectorClass<StringClass> names(8000);
	m_assetManager->Create_Asset_List(names);

	const char* leafname = strrchr(mapname, '\\');
	if (leafname)
		++leafname;					// point to first character after the last backslash
	else
		leafname = mapname;		// point to the start of the filename

	char buf[256];
	int idx = 1;
	while (true)
	{
		sprintf(buf, "AssetUsage_%s_%04d.txt",leafname,idx);
		if (access(buf, 0) != 0)
			break;	// it exists, we're good
		++idx;
	}
	
	FILE *fp = fopen(buf, "w");
	if (fp)
	{
		for (int i=0; i<names.Count(); i++) 
		{
			const char* n = names[i];
			fprintf(fp, "%s\n", n);
		}
		fclose(fp);
	}
}
#endif

//-------------------------------------------------------------------------------------------------
static void drawFramerateBar(void)
{
	static UnsignedInt prevTime = Clock_Milliseconds();
	UnsignedInt now = Clock_Milliseconds();
	Real percTime = (1000.0f / (now - prevTime) ) / (1000.0f / TheGlobalData->m_framesPerSecondLimit);

	if (percTime > 1.0f)
		percTime = 1.0f;
	else if (percTime < 0.0f)
		percTime = 0.0f;
	Int width = REAL_TO_INT(percTime * TheDisplay->getWidth());
	UnsignedInt colorToUse = GameMakeColor( REAL_TO_UNSIGNEDBYTE((1.0f - percTime) * 255), 
																					REAL_TO_UNSIGNEDBYTE(percTime * 255), 
																					0, 
																					0x7F);

	TheDisplay->drawFillRect(1, 1, width, 15, colorToUse);
	prevTime = now;
}

Bool W3DDisplay::supportsPerPixelLighting(void) const
{
	return DX8Wrapper::Supports_Per_Pixel_Lighting();
}

Bool W3DDisplay::supportsHemisphericAmbient(void) const
{
	return DX8Wrapper::Supports_Hemispheric_Ambient();
}

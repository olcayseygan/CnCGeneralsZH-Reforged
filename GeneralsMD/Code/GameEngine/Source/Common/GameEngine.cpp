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

// GameEngine.cpp /////////////////////////////////////////////////////////////////////////////////
// Implementation of the Game Engine singleton
// Author: Michael S. Booth, April 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "zhio.h"
#include "Common/MessageBoxFlags.h"	// MessageBoxWrapper and its flags
#include "Platform/SleepMilliseconds.h"
#include "Platform/ModernWaterBuild.h"
#if !defined(_WIN32)
#include <unistd.h>		// getpid, for the model-checksum cache's scratch file
#endif
#include "Lib/Clock.h"
#include <exception>
#include <thread>		// the picture cap spins its last millisecond on std::this_thread::yield

#include "Lib/WideCharFns.h"
#include "Common/EarlyCommandLine.h"

#include "Common/ActionManager.h"
#include "Common/AudioAffect.h"
#include "Common/BuildAssistant.h"
#include "Common/CommandStore.h"
#include "Common/CRCDebug.h"
#include "Common/crc.h"
#include "Common/Radar.h"
#include "Common/PlayerTemplate.h"
#include "Common/Team.h"
#include "Common/PlayerList.h"
#include "Common/Player.h"
#include "Common/GameAudio.h"
#include "Common/GameEngine.h"
#include "Common/INI.h"
#include "Common/INIException.h"
#include "Common/MatchHistory.h"
#include "Common/MessageStream.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/LocalFileSystem.h"
#include "Common/CDManager.h"
#include "Common/GlobalData.h"
#include "Common/InstallFiles.h"
#include "Common/OptionsCatalog.h"		// frameRateLimitForLevel, the picture cap's rate
#include "Common/PerfTimer.h"
#include "Common/JobSystem.h"
#include "Common/LogicThread.h"
#include "GameLogic/TerrainLogic.h"		// -autocamera needs the map extent and the ground height
#include "Common/RandomValue.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ModuleFactory.h"
#include "Common/Debug.h"
#include "Common/StartupProgress.h"
#include "Common/StackDump.h"		// the recent throws' stacks, when an exception ends the game
#include "Common/GameState.h"
#include "Common/GameStateMap.h"
#include "Common/Science.h"
#include "Common/FunctionLexicon.h"
#include "Common/CommandLine.h"
#include "Common/DamageFX.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Recorder.h"
#include "Common/SpecialPower.h"
#include "Common/TerrainTypes.h"
#include "Common/Upgrade.h"
#include "Common/UserPreferences.h"
#include "Common/SkirmishPreferences.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"
#include "Common/GameLOD.h"
#include "Common/Registry.h"
#include "Common/GameCommon.h"	// FOR THE ALLOW_DEBUG_CHEATS_IN_RELEASE #define

#include "GameLogic/Armor.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"		// the headless run summary reports the match's pathfinder totals
#include "GameLogic/AodDirector.h"		// -aodlevel
#include "GameLogic/KothDirector.h"		// -kothtarget, -kothminutes
#include "GameLogic/DeathmatchDirector.h"		// -dmtarget, -dmminutes
#include "GameLogic/CaveSystem.h"
#include "GameLogic/CrateSystem.h"
#include "GameLogic/Damage.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "Common/ControlServer.h"		// -control: the WebSocket that drives the game from outside
#include "GameLogic/RankInfo.h"
#include "GameLogic/ScenarioDrill.h"		// -scenario says at the end how much of the file ran
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"

#include "GameClient/CampaignManager.h"		// -campaign
#include "GameClient/ChallengeGenerals.h"		// -campaign with a challenge
#include "GameClient/ChromaKeyboard.h"
#include "GameClient/CinemaDirector.h"
#include "GameClient/Display.h"
#include "GameClient/FXList.h"
#include "GameClient/TankSkin.h"		// -wearskins
#include "GameClient/GameClient.h"
#include "GameClient/HotKey.h"
#include "GameClient/Keyboard.h"
#include "GameClient/Shell.h"
#include "GameClient/GameText.h"
#include "GameClient/OpeningDoors.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Water.h"
#include "GameClient/TerrainRoads.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/MapUtil.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/Drawable.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/ControlBar.h"		// -uidrill works the command bar the way a player does
#include "GameClient/InGameUI.h"		// -resdrill selects a building before it changes the mode
#include "GameClient/ObserverCamera.h"	// -directorscout counts the fights of a headless run
#include "GameLogic/Object.h"

#include "GameNetwork/GameInfo.h"
#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/WOLBrowser/WebBrowser.h"
#include "GameNetwork/LANAPI.h"
#include "GameNetwork/LANAPICallbacks.h"
#include "GameNetwork/NetworkUtil.h"
#include "GameNetwork/GameSpy/GameResultsThread.h"
#include "GameNetwork/Online/OnlineQueues.h"
#include "GameNetwork/GeneralsOnline/OnlineBridge.h"

#include "Common/version.h"
#include "BuildFingerprint.h"		// ZH_BUILD_FINGERPRINT: ModelChecksums.txt is kept per build

#ifdef _INTERNAL
// for occasional debugging...
//#pragma optimize("", off)
//#pragma MESSAGE("************************************** WARNING, optimization disabled for debugging purposes")
#endif

//-------------------------------------------------------------------------------------------------

#ifdef DEBUG_CRC
class DeepCRCSanityCheck : public SubsystemInterface
{
public:
	DeepCRCSanityCheck() {}
	virtual ~DeepCRCSanityCheck() {}

	virtual void init(void) {}
	virtual void reset(void);
	virtual void update(void) {}

protected:
};

DeepCRCSanityCheck *TheDeepCRCSanityCheck = NULL;

void DeepCRCSanityCheck::reset(void)
{
	static Int timesThrough = 0;
	static UnsignedInt lastCRC = 0;

	// EA wrote the whole deep CRC out to CRCAfter<n>Maps.dat in the user data folder here, on every
	// player's machine, for a comparison only this function makes and only against the number.  A
	// folder that refused the write threw out of the shell map's first frame as "Uncaught exception
	// in WinMain"; the number alone is all the check needs.  Not the light CRC a frame sends, though:
	// that one folds in the logic random seed, which every match moves and the next match seeds again,
	// so it differed after every game and Debug asserted on the first reset after one.  EA's deep CRC
	// was taken in save mode and never had the seed in it.
	UnsignedInt thisCRC = TheGameLogic->getCRC( CRC_RECALC_WITHOUT_SEED );

	DEBUG_LOG(("DeepCRCSanityCheck: CRC is %X\n", thisCRC));
	DEBUG_ASSERTCRASH(timesThrough == 0 || thisCRC == lastCRC,
		("CRC after reset did not match beginning CRC!\nNetwork games won't work after this.\nOld: 0x%8.8X, New: 0x%8.8X",
		lastCRC, thisCRC));
	lastCRC = thisCRC;

	timesThrough++;
}
#endif // DEBUG_CRC

//-------------------------------------------------------------------------------------------------
/// The GameEngine singleton instance
GameEngine *TheGameEngine = NULL;

//-------------------------------------------------------------------------------------------------
SubsystemInterfaceList* TheSubsystemList = NULL;

//-------------------------------------------------------------------------------------------------
/* Two machines died of 0xC0000374 at every stage from the EA logo to a map load, four times with the
	 log ending just before the Direct3D device was made: something writes past a heap block while the
	 game starts, and the heap only notices later, somewhere else.  The process heap is walked before and
	 after every subsystem's init, and the first walk that finds it broken says between which two, which
	 is the line a crash report's log tail carries.  Startup only; once broken, no more walks. */
static Int s_startupHeapChecks = 0;
static Bool s_startupHeapBroken = FALSE;

static void startupHeapCheck( const char *when, const AsciiString &name )
{
#if defined(_WIN32)
	if ( s_startupHeapBroken )
		return;
	++s_startupHeapChecks;
	if ( !HeapValidate( GetProcessHeap(), 0, NULL ) )
	{
		s_startupHeapBroken = TRUE;
		DEBUG_LOG(( "HEAPCHECK: the process heap is corrupt %s %s (check %d)\n", when, name.str(), s_startupHeapChecks ));
	}
#endif
}

//-------------------------------------------------------------------------------------------------
/** One more step of the load is behind us.  Windows lays a "not responding" copy over a window that is
	* pressed after five seconds without asking for its messages, and over the opening's table with it,
	* so the game asks here and leaves every message where it is. */
//-------------------------------------------------------------------------------------------------
static void noteStartupStep( void )
{
	++StartupProgress::steps;
#if defined(_WIN32)
	MSG waiting;
	PeekMessage( &waiting, NULL, 0, 0, PM_NOREMOVE | PM_QS_INPUT );
#endif
}

//-------------------------------------------------------------------------------------------------
template<class SUBSYSTEM>
void initSubsystem(SUBSYSTEM*& sysref, AsciiString name, SUBSYSTEM* sys, Xfer *pXfer,  const char* path1 = NULL,
									 const char* path2 = NULL, const char* dirpath = NULL)
{
	startupHeapCheck( "before", name );
	sysref = sys;
	TheSubsystemList->initSubsystem(sys, path1, path2, dirpath, pXfer, name);
	startupHeapCheck( "after", name );
	noteStartupStep();
}

//-------------------------------------------------------------------------------------------------
/** A store a faction is made of.  With -modfactions the plain load sees retail's files only, and
	* then each mod's load under that mod's names (INI::loadModPasses); a mod's Default\ file never
	* loads.  With no full -mod this is initSubsystem. */
//-------------------------------------------------------------------------------------------------
template<class SUBSYSTEM>
void initFactionSubsystem(SUBSYSTEM*& sysref, AsciiString name, SUBSYSTEM* sys, Xfer *pXfer, const char* path1,
													const char* path2, const char* dirpath = NULL)
{
	initSubsystem(sysref, name, sys, pXfer, path1, path2, dirpath);
	INI::loadModPasses(dirpath != NULL ? dirpath : path2, pXfer, dirpath != NULL);
}

//-------------------------------------------------------------------------------------------------
#if defined(_WIN32)
extern HINSTANCE ApplicationHInstance;  ///< our application instance
extern CComModule _Module;		// ATL's module, for the embedded browser's COM; nothing off Windows uses COM
#endif

//-------------------------------------------------------------------------------------------------
/* An ErrorCode is a bare C++ throw, and by the time a catch here runs the frames that threw are gone:
	 the crash report's stack starts at the catch.  Crash reports 4032, 4056 and 4073 (ERROR_OUT_OF_MEMORY)
	 and 3946 (ERROR_BAD_ARG) named no thrower at all.  A first-chance handler keeps the return addresses
	 of the last few throws, any thread, and a catch that ends the game writes them into the log.  A ring,
	 not one slot: a throw on the logic thread reaches the main thread as a rethrow, which is a throw too.
	 Racy by design; a torn entry costs one wrong line in a dying process. */
#if defined(_WIN32)
static const ULONG THROW_RING_SIZE = 4;
// deep enough that the five or so dispatch frames (this handler, RtlpCallVectoredHandlers,
// RtlDispatchException, RaiseException, _CxxThrowException) still leave the thrower's callers
static const ULONG THROW_STACK_DEPTH = 28;
static void *s_throwStacks[ THROW_RING_SIZE ][ THROW_STACK_DEPTH ];
static DWORD s_throwThreads[ THROW_RING_SIZE ];
static volatile LONG s_throwCount = 0;

static LONG CALLBACK recordCxxThrow( EXCEPTION_POINTERS *info )
{
	const EXCEPTION_RECORD *rec = info->ExceptionRecord;
	// MSVC's code for a C++ throw, and only the exe's own: [3] is the ThrowImageBase on x64 and ARM64,
	// so a driver's or a runtime DLL's internal throw cannot push ours out of the four slots
	if (rec->ExceptionCode == 0xE06D7363 && rec->NumberParameters >= 4
		&& rec->ExceptionInformation[ 3 ] == (ULONG_PTR)GetModuleHandle( NULL ))
	{
		const ULONG slot = ( (ULONG)InterlockedIncrement( &s_throwCount ) - 1 ) % THROW_RING_SIZE;
		memset( s_throwStacks[ slot ], 0, sizeof( s_throwStacks[ slot ] ) );
		::CaptureStackBackTrace( 1, THROW_STACK_DEPTH, s_throwStacks[ slot ], NULL );	// 1: not this frame
		s_throwThreads[ slot ] = GetCurrentThreadId();
	}
	return EXCEPTION_CONTINUE_SEARCH;
}
#endif

static void installThrowRecorder()
{
#if defined(_WIN32)
	static PVOID handler = AddVectoredExceptionHandler( 0, recordCxxThrow );
	(void)handler;
#endif
}

/* Oldest first, so the throw that started it comes before the rethrows it set off.  The first few
	 frames of each are the exception dispatch and _CxxThrowException; the thrower follows them. */
static void logRecentThrows()
{
#if defined(_WIN32)
	const ULONG count = (ULONG)s_throwCount;
	void *stacks[ THROW_RING_SIZE ][ THROW_STACK_DEPTH ];
	DWORD threads[ THROW_RING_SIZE ];
	memcpy( stacks, s_throwStacks, sizeof( stacks ) );
	memcpy( threads, s_throwThreads, sizeof( threads ) );
	const ULONG first = count > THROW_RING_SIZE ? count - THROW_RING_SIZE : 0;
	for( ULONG n = first; n != count; n++ )
	{
		const ULONG slot = n % THROW_RING_SIZE;
		DEBUG_LOG(( "C++ throw %u of %u, thread %u:\n", (UnsignedInt)( n + 1 ), (UnsignedInt)count, (UnsignedInt)threads[ slot ] ));
		StackDumpFromAddresses( stacks[ slot ], THROW_STACK_DEPTH, NULL );
	}
#endif
}

//-------------------------------------------------------------------------------------------------
static void updateTGAtoDDS();

//-------------------------------------------------------------------------------------------------
/** A file logic reads that no subsystem loads through the INI checksum, as it resolved on this
	* machine, byte for byte. */
//-------------------------------------------------------------------------------------------------
static void checksumFileContents( XferCRC &xferCRC, const char *path )
{
	File *file = TheFileSystem->openFile( path, File::READ );
	Int fileSize = file->size();
	char *contents = file->readEntireAndClose();
	xferCRC.xferUser( contents, fileSize );
	delete [] contents;
}

/** A mod's own models place its units' fire points, turret pivots and docks as retail's do, so two
	* machines with the same mod INIs and different mod models (an art-only update of the mod) would join and
	* split on the first shot.  Each mod's models go in whole, under the M<n>~ name that reaches its copy. */
static void checksumModModels( XferCRC &xferCRC )
{
	for (Int mod = 0; TheGlobalData->m_modFactions && mod < (Int)TheGlobalData->m_mods.size(); ++mod)
	{
		FilenameList models;
		TheFileSystem->setFocus( mod );
		TheFileSystem->getFileListInDirectory( AsciiString( "Art\\W3D\\" ), AsciiString( "*.w3d" ), models, TRUE );
		TheFileSystem->setFocus( FILE_FOCUS_ALL );
		// ponytail: whole files read at every start (ShockWave's 124 MB archive); the model cache of
		// checksumModels if a mod's start gets slow
		for (FilenameListIter it = models.begin(); it != models.end(); ++it)
		{
			const char *path = it->str();
			const char *name = strrchr( path, '\\' ) ? strrchr( path, '\\' ) + 1 : path;
			AsciiString prefixed( std::string( path, name - path ).c_str() );
			AsciiString modName;
			modName.format( "M%d~%s", mod + 1, name );
			prefixed.concat( modName );
			checksumFileContents( xferCRC, prefixed.str() );
		}
		DEBUG_LOG(("MODNS M%d~ models in the INI CRC: %d\n", mod + 1, (Int)models.size()));
	}
}

/// each mod's own copy of the file, with -modfactions
static void checksumModFiles( XferCRC &xferCRC, const char *path )
{
	for (Int mod = 0; TheGlobalData->m_modFactions && mod < (Int)TheGlobalData->m_mods.size(); ++mod)
	{
		TheFileSystem->setFocus( mod );
		if (TheFileSystem->doesFileExist( path ))
			checksumFileContents( xferCRC, path );
		TheFileSystem->setFocus( FILE_FOCUS_ALL );
	}
}

/** The same for the command buttons and sets and the Challenge: retail's file, then the mods', as
	* ControlBar::init loads them. */
static void checksumFactionFile( XferCRC &xferCRC, const char *path )
{
	checksumFileContents( xferCRC, path );
	checksumModFiles( xferCRC, path );
}

//-------------------------------------------------------------------------------------------------
/** What a model's bytes hashed to, and the size and write time of the file they were read out of:
	* the archive the model resolved to, or the loose model itself. */
//-------------------------------------------------------------------------------------------------
struct ModelChecksum
{
	FileInfo source;
	UnsignedInt crc;
};
typedef std::map<std::string, ModelChecksum> ModelChecksumMap;	///< keyed "source|model"

static const char *MODEL_CHECKSUM_CACHE = "ModelChecksums.txt";
static const Int MODEL_CHECKSUM_LINE_LENGTH = 1024;

/* The first line names the format and the build that wrote the file; a file without it, or from any
	 other build, is read as no file at all.  v4.0.0 trusted every line on size and write time alone, so
	 the folder in Documents, which outlives every reinstall, carried a model's CRC from one install or
	 one build into the next, and a clean install was refused every online join as "another version"
	 until the player deleted the folder.  Format 2 also keys a line on the archive's full path, so two
	 installs sharing one Documents folder no longer share lines either.  Format 3 hashes a model's
	 logic view (FileSystem::modelLogicView) instead of its bytes. */
static const Int MODEL_CHECKSUM_FORMAT = 3;

static AsciiString modelChecksumCacheHeader( void )
{
	AsciiString header;
	header.format( "ModelChecksums %d %08X", MODEL_CHECKSUM_FORMAT, (UnsignedInt)ZH_BUILD_FINGERPRINT );
	return header;
}

/** The source as the line keys it: the archive or loose model's full path, not the one relative to the
	* install the file system mounted it under. */
static AsciiString modelChecksumSourceKey( const AsciiString &source )
{
	const char *s = source.str();
	if (s[0] == '\\' || s[0] == '/' || (s[0] != 0 && s[1] == ':'))
		return source;
	AsciiString full = TheLocalFileSystem->getCurrentDirectory();
#if defined(_WIN32)
	full.concat( '\\' );
#else
	full.concat( '/' );
#endif
	full.concat( source );
	return full;
}

static AsciiString modelChecksumCachePath( void )
{
	AsciiString path = TheGlobalData->getPath_UserData();
	path.concat( MODEL_CHECKSUM_CACHE );
	return path;
}

static ModelChecksumMap readModelChecksumCache( void )
{
	ModelChecksumMap cache;
	FILE *cacheFile = zh_fopen( modelChecksumCachePath().str(), "r" );
	if (cacheFile == NULL)
		return cache;		// the first start on this machine, or the file was deleted

	char line[MODEL_CHECKSUM_LINE_LENGTH];
	AsciiString header;
	if (fgets( line, sizeof( line ), cacheFile ))
	{
		header = line;
		header.trim();
	}
	if (header != modelChecksumCacheHeader())
	{
		DEBUG_LOG(( "ModelChecksums.txt is from another build or format ('%s'); every model is read again\n", header.str() ));
		fclose( cacheFile );
		return cache;
	}
	while (fgets( line, sizeof( line ), cacheFile ))
	{
		ModelChecksum entry;
		Int keyOffset = 0;
		if (sscanf( line, "%x %d %d %d %d %n", &entry.crc, &entry.source.sizeHigh, &entry.source.sizeLow,
				&entry.source.timestampHigh, &entry.source.timestampLow, &keyOffset ) != 5)
			continue;		// a torn line from a copy killed mid-write reads again from the model

		std::string key( line + keyOffset );
		key.erase( key.find_last_not_of( "\r\n" ) + 1 );
		cache[key] = entry;
	}
	fclose( cacheFile );
	return cache;
}

/** Written beside and moved over the old one, so a second copy starting at the same moment reads
	* one whole file or the other and never half of each. */
static void writeModelChecksumCache( const ModelChecksumMap &cache )
{
	AsciiString finalPath = modelChecksumCachePath();
	AsciiString scratchPath;
#if defined(_WIN32)
	scratchPath.format( "%s.%u", finalPath.str(), (UnsignedInt)GetCurrentProcessId() );
#else
	scratchPath.format( "%s.%u", finalPath.str(), (UnsignedInt)getpid() );
#endif

	FILE *cacheFile = zh_fopen( scratchPath.str(), "w" );
	if (cacheFile == NULL)
		return;		// a read-only user folder costs the next start a full read, nothing else

	fprintf( cacheFile, "%s\n", modelChecksumCacheHeader().str() );
	for( ModelChecksumMap::const_iterator it = cache.begin(); it != cache.end(); ++it )
	{
		const ModelChecksum &entry = it->second;
		fprintf( cacheFile, "%08X %d %d %d %d %s\n", entry.crc, entry.source.sizeHigh, entry.source.sizeLow,
			entry.source.timestampHigh, entry.source.timestampLow, it->first.c_str() );
	}
	fclose( cacheFile );
	if (!TheLocalFileSystem->moveFileReplacing( scratchPath.str(), finalPath.str() ))
		TheLocalFileSystem->deleteFile( scratchPath.str() );		// another copy holds it open; its own write will do
}

static Bool isSameFile( const FileInfo &left, const FileInfo &right )
{
	return left.sizeHigh == right.sizeHigh && left.sizeLow == right.sizeLow
		&& left.timestampHigh == right.timestampHigh && left.timestampLow == right.timestampLow;
}

//-------------------------------------------------------------------------------------------------
/** Every model's bones place fire points, turret pivots and dock positions in logic, so a model
	* that differs between two machines splits their match.  Each model's logic view
	* (FileSystem::modelLogicView: every chunk but the meshes that are only drawn) goes into the checksum
	* as retail resolves it: a loose model beats every archive, and a later patch archive beats an
	* earlier one, but a model in the fork's Reforged*.big counts as the retail copy it covers.  So
	* the rebuilt models are a download a player may skip or switch off (Options > Detailed Models)
	* and Classic Graphics, which mounts none of them, keeps the same checksum.  That holds because
	* Tools/artpack.py only packs a model that keeps every retail bone where retail has it: what the
	* logic reads of a model is its bones, never its meshes, a bridge's pieces excepted (their
	* vertices give the bridge its width).
	* Reading all of them is about 375 MB, so what a model hashed to is kept in the user folder
	* against the size and write time of the file it came from, and read again only when that file
	* changes.
	* The fork's own loose textures go in after the models, loose only and through the same cache: of a
	* name EA ships, the fork's copy is the one loose file the game draws (FileSystem::looseTextureRefused),
	* so an edited one has to refuse the join like an edited model. */
//-------------------------------------------------------------------------------------------------
static void checksumModels( XferCRC &xferCRC )
{
	FilenameList models;
	TheFileSystem->getFileListInDirectory( AsciiString( "Art\\W3D\\" ), AsciiString( "*.w3d" ), models, TRUE );
	std::vector<AsciiString> files( models.begin(), models.end() );
	const size_t modelCount = files.size();
	const std::set<std::string> &forkTextures = FileSystem::forkTextures();
	for( std::set<std::string>::const_iterator it = forkTextures.begin(); it != forkTextures.end(); ++it )
	{
		AsciiString texture( "art\\textures\\" );
		texture.concat( it->c_str() );
		files.push_back( texture );
	}

	const ModelChecksumMap cache = readModelChecksumCache();
	ModelChecksumMap current;
	Int modelsRead = 0, modelsCounted = 0;

	for( size_t i = 0; i < files.size(); ++i )
	{
		AsciiString model = files[i];
		model.toLower();
		// the versus load screen's hillside (LSScene) is drawn only while a match loads and no logic reads
		// it, so a build without it still joins one with it.  The FractalTrees option's models the same: the
		// logic knows only the map's own tree
		static const char SHOWCASE_SCENE_PREFIX[] = "art\\w3d\\lsscene";
		static const char FRACTAL_TREE_PREFIX[] = "art\\w3d\\fractal";
		if( i < modelCount && (strncmp( model.str(), SHOWCASE_SCENE_PREFIX, sizeof( SHOWCASE_SCENE_PREFIX ) - 1 ) == 0
			|| strncmp( model.str(), FRACTAL_TREE_PREFIX, sizeof( FRACTAL_TREE_PREFIX ) - 1 ) == 0) )
			continue;

		// retail's and the fork's models only; a mod's own are checksumModModels'
		const Bool loose = TheLocalFileSystem->doesFileExist( model.str() );
		// a fork texture with no loose copy is drawn from nowhere the CRC could vouch for: left out
		AsciiString source = loose ? model
			: i < modelCount ? TheArchiveFileSystem->getRetailArchiveFilenameForFile( model ) : AsciiString::TheEmptyString;
		if (source.isEmpty())
			continue;		// only a Reforged archive has it, so a player without one has nothing to hash
		++modelsCounted;

		ModelChecksum entry;
		Bool sourceKnown = TheLocalFileSystem->getFileInfo( source, &entry.source );

		std::string key( modelChecksumSourceKey( source ).str() );
		key.append( "|" );
		key.append( model.str() );

		ModelChecksumMap::const_iterator cached = cache.find( key );
		if (sourceKnown && cached != cache.end() && isSameFile( cached->second.source, entry.source ))
		{
			entry.crc = cached->second.crc;
		}
		else
		{
			// the loose master, never the Reforged batch copy TheFileSystem may hand the renderer instead
			File *file = loose ? TheLocalFileSystem->openFile( model.str(), File::READ ) : TheArchiveFileSystem->openRetailFile( model );
			if (file != NULL)
			{
				Int fileSize = file->size();
				char *contents = file->readEntireAndClose();
				CRC modelCRC;
				if (i < modelCount)
				{
					const std::string view = FileSystem::modelLogicView( contents, (UnsignedInt)fileSize );
					modelCRC.computeCRC( view.data(), (Int)view.size() );
				}
				else
					modelCRC.computeCRC( contents, fileSize );
				delete [] contents;
				entry.crc = modelCRC.get();
				++modelsRead;
			}
			else
			{
				// There but not readable: a build's copy into Run\Art\W3D holding it, a lock, no rights.
				// Its name goes in with no bytes, so this start's CRC refuses every join rather than
				// vouching for a file nobody read, and it stays out of the cache to be read next start.
				DEBUG_LOG(( "INI CRC: %s would not open; counted as unread, so this start's CRC matches no one's\n", model.str() ));
				entry.crc = 0;
				sourceKnown = FALSE;
			}
		}
		if (sourceKnown)
			current[key] = entry;

		xferCRC.xferUser( const_cast<char *>( model.str() ), model.getLength() );
		xferCRC.xferUnsignedInt( &entry.crc );
	}

	if (modelsRead > 0)
		writeModelChecksumCache( current );
	DEBUG_LOG(( "INI CRC covers %d models and fork textures, %d of them read this start\n", modelsCounted, modelsRead ));
}

Int GameEngine::getFramesPerSecondLimit( void )
{
	return m_maxFPS;
}

//-------------------------------------------------------------------------------------------------
static const UnsignedInt LOGIC_RATE_SAMPLE_MS = 500;

/** A half-second sample is a count of whole frames, so a steady 30Hz reads 28 one sample and 32
		the next, and every countdown dividing by it read 20s, 21s, 19s. The average over the last few
		seconds takes that out, and the shown number only moves once the average has left it by a full
		step, so a rate sitting on x.5 does not flip between two values while a real drop still gets
		through in a second or two.

		Until the window has filled, the average is the plain mean of what it has: the first samples
		after a load run far over the real rate, and letting the first one stand for the whole window
		kept that number on screen for the opening seconds of every match. */
void RateReading::add( Real sample )
{
	const Int WINDOW = 8;								// samples that count once there are enough: about four seconds
	const Real MIN_STEP = 0.75f;				// over half, or an average settling on 20 from above sticks at 21
	const Real STEP_FRACTION = 0.02f;		// the step at high rates, where one frame is less than 1%

	if( samples < WINDOW )
		++samples;
	average += ( sample - average ) / samples;
	const Real step = max( MIN_STEP, shown * STEP_FRACTION );
	if( samples == 1 || fabs( average - shown ) >= step )
		shown = REAL_TO_INT( average + 0.5f );
}

/** A build time on screen is a promise about how long you will wait, and the limit is only the
		rate the logic is asked for.  A match that has sunk to 10 frames a second takes three times as
		long over a 300 frame barracks as the 30 it was asked for, so the countdown says 30s, not 10s.
		Client only: the wall clock is in it, and nothing in GameLogic may decide by it. */
void GameEngine::sampleLogicRate( void )
{
	if( TheGameLogic == NULL || TheGameLogic->isGamePaused() )
	{
		m_logicRateSampleMs = 0;
		return;
	}

	const UnsignedInt nowMs = Clock_Milliseconds();
	const UnsignedInt frame = TheGameLogic->getFrame();
	if( m_logicRateSampleMs == 0 || frame < m_logicRateSampleFrame )
	{
		m_logicRateSampleMs = nowMs;
		m_logicRateSampleFrame = frame;
		return;
	}

	const UnsignedInt elapsedMs = nowMs - m_logicRateSampleMs;
	if( elapsedMs < LOGIC_RATE_SAMPLE_MS )
		return;

	m_measuredLogicFps.add( (frame - m_logicRateSampleFrame) * 1000.0f / elapsedMs );
	m_logicRateSampleMs = nowMs;
	m_logicRateSampleFrame = frame;
}

Int GameEngine::getLogicFramesPerSecond( void )
{
	// a stalled network game has no rate at all, and no countdown can say how long that lasts
	if( m_measuredLogicFps.shown > 0 )
		return m_measuredLogicFps.shown;
	return m_maxFPS > 0 ? m_maxFPS : LOGICFRAMES_PER_SECOND;
}

//-------------------------------------------------------------------------------------------------
GameEngine::GameEngine( void )
{
	// Set the time slice size to 1 ms.
	Clock_Begin_Fine_Resolution();

	// initialize to non garbage values
	m_maxFPS = 0;
	m_logicRateSampleMs = 0;
	m_logicRateSampleFrame = 0;
	m_quitting = FALSE;
	m_isActive = FALSE;

#if defined(_WIN32)
	_Module.Init(NULL, ApplicationHInstance);
#endif
}

//-------------------------------------------------------------------------------------------------
GameEngine::~GameEngine()
{
	//extern std::vector<std::string>	preloadTextureNamesGlobalHack;
	//preloadTextureNamesGlobalHack.clear();

	// Debug.cpp puts an assertion up as a modal dialog only while the game is windowed, because a
	// dialog over a fullscreen device deadlocks. Teardown is neither: the device is on its way out
	// under us, and a dialog raised here hangs the process on exit with nothing on screen. Say we
	// are not windowed and every assertion from here on goes to the log instead.
	extern bool DX8Wrapper_IsWindowed;
	DX8Wrapper_IsWindowed = false;

	// close the control socket before anything it can reach is torn down
	ControlServer_shutdown();

	shutdownChromaKeyboard();

	delete TheMapCache;
	TheMapCache = NULL;

//	delete TheShell;
//	TheShell = NULL;

	TheGameResultsQueue->endThreads();

	// Tear the game world down while every subsystem can still see every other one.
	// shutdownAll deletes in reverse registration order, which kills ThePlayerList and
	// TheRadar before TheTeamFactory and TheGameLogic - and Player::~Player NULLs the
	// owning player of each team prototype on its way out, so TeamFactory's own teardown
	// then walked dead pointers and faulted twice on every exit.  Each fault cost a full
	// dbghelp symbolization of an 80MB pdb: that was the several-second stall on quit.
	// resetAll() is the same call made between games, and PlayerList::reset() clears the
	// teams before the players, so afterwards shutdownAll has an empty world to free.
	TheSubsystemList->resetAll();

	TheSubsystemList->shutdownAll();
	delete TheSubsystemList;
	TheSubsystemList = NULL;

	delete TheNetwork;
	TheNetwork = NULL;

	delete TheCommandList;
	TheCommandList = NULL;

	delete TheNameKeyGenerator;
	TheNameKeyGenerator = NULL;

	delete TheFileSystem;
	TheFileSystem = NULL;

	if (TheGameLODManager)
		delete TheGameLODManager;

	Drawable::killStaticImages();

#if defined(_WIN32)
	_Module.Term();
#endif

	/* After everything that could still fork.  parallel_for never returns with work in flight, so
		 there is nothing to drain here - but a worker parked on the semaphore still has to be told
		 to leave, or the process waits on it at exit. */
	JobSystem::shutdown();
	LogicThread::shutdown();

#ifdef PERF_TIMERS
	PerfGather::termPerfDump();
#endif

	// Restore the previous time slice for Windows.
	Clock_End_Fine_Resolution();
}

void GameEngine::setFramesPerSecondLimit( Int fps )
{
	DEBUG_LOG(("GameEngine::setFramesPerSecondLimit() - setting max fps to %d (TheGlobalData->m_useFpsLimit == %d)\n", fps, TheGlobalData->m_useFpsLimit));
	m_maxFPS = fps;

	// the speed keys change the rate on purpose; the countdowns start again from the next sample
	// rather than taking the average's seconds to walk over
	m_measuredLogicFps.restart();
}

/* -replay <file>: the name the command line asked for, opened after init()'s resetAll().  See
	 the .rep branch in init() for why it cannot be opened where it is parsed. */
static AsciiString thePendingReplayFile;

/* -loadsave <file>: same deferral, same reason. A save game rebuilds the whole world, and doing
	 that before init()'s resetAll() would have resetAll tear it straight back down again. */
static AsciiString thePendingSaveFile;

/* -file <map>: a single player game on that map, queued after init()'s resetAll() as the replay
	 and the save are, so nothing the reset tears down is set up for it beforehand. */
static AsciiString thePendingMapFile;

/** Open the save game -loadsave named, once every subsystem has been reset.
	*
	* This is doLoadGame() in PopupSaveLoad.cpp without the menu: prepare a single player game, load,
	* and fall back to the shell if the load fails. */
static void startPendingSaveGame( void )
{
	AvailableGameInfo gameInfo;
	gameInfo.next = NULL;
	gameInfo.prev = NULL;
	// A leaf name, not a path: everything downstream calls getFilePathInSaveDirectory on it, so a
	// full path here gets the save directory glued in front of it a second time and loadGame then
	// answers SC_FILE_NOT_FOUND for a file that is plainly there.
	gameInfo.filename = thePendingSaveFile;

	/* Ask first. Neither getSaveGameInfoFromFile nor loadGame survives a name that is not there -
		 the first reads out of an xfer that never opened - and a file name typed on a command line is
		 exactly the sort of thing that is not there. Without this the switch faulted on a typo. */
	if (!TheGameState->doesSaveGameExist( thePendingSaveFile ))
	{
		DEBUG_LOG(("-loadsave: '%s' does not exist\n", gameInfo.filename.str()));
		// A run driven entirely from the command line has nobody at the keyboard, so dropping it
		// into the main menu means a process that never ends. Say what went wrong and stop.
		if (TheGlobalData->m_headless)
			TheGameEngine->setQuitting( TRUE );
		else
			TheWritableGlobalData->m_shellMapOn = TRUE;
		return;
	}

	// getSaveGameInfoFromFile opens the name it is handed as-is, so give it the path (the menu's
	// iterateSaveFiles callback does the same).  A broken file throws out of the header read, which
	// the menu's callback catches too; nothing is set up yet, so it ends like a name not there.
	try
	{
		TheGameState->getSaveGameInfoFromFile(
			TheGameState->getFilePathInSaveDirectory( thePendingSaveFile ), &gameInfo.saveGameInfo );
	}
	catch( ... )
	{
		DEBUG_LOG(("-loadsave: '%s' could not be loaded, its header is broken\n", gameInfo.filename.str()));
		if (TheGlobalData->m_headless)
			TheGameEngine->setQuitting( TRUE );
		else
			TheWritableGlobalData->m_shellMapOn = TRUE;
		return;
	}

	// A mission save starts its map afresh with a new game message of its own.  Prepared here as
	// well, loadGame clears that prepared game first, and clearing a game in a run started from the
	// command line quits it.
	if (gameInfo.saveGameInfo.saveFileType != SAVE_FILE_TYPE_MISSION)
		TheGameLogic->prepareNewGame( GAME_SINGLE_PLAYER, DIFFICULTY_NORMAL, 0 );

	if (TheGameState->loadGame( gameInfo ) != SC_OK)
	{
		DEBUG_LOG(("-loadsave: '%s' could not be loaded\n", gameInfo.filename.str()));
		if (TheGameLogic->isInGame())
			TheGameLogic->clearGameData( FALSE );
		if (TheGlobalData->m_headless)
			TheGameEngine->setQuitting( TRUE );
		else
			TheWritableGlobalData->m_shellMapOn = TRUE;
	}
}

/** -----------------------------------------------------------------------------------------------
 * -autoskirmish <n>: build a skirmish slot list from the command line and launch it without going
 * through the menus.  This is reallyDoStart() in SkirmishGameOptionsMenu.cpp minus the GUI: the
 * slots only have to say who is occupied and who is an AI, because GameLogic::startNewGame resolves
 * a -1 faction, colour and start position itself (populateRandomSideAndColor,
 * populateRandomStartPosition).  Meant for unattended runs - eight AI players fighting at whatever
 * frame rate the machine gives, with the local slot watching.
 */
static void startAutoSkirmish( Int numPlayersWanted )
{
	AsciiString mapName = TheGlobalData->m_mapName;
	if (mapName.isEmpty())
	{
		DEBUG_LOG(("-autoskirmish: no -map was given\n"));
		return;
	}

	const MapMetaData *md = TheMapCache->findMap( mapName );
	if (md == NULL)
	{
		DEBUG_LOG(("-autoskirmish: '%s' is not in the map cache\n", mapName.str()));
		return;
	}
	if (!md->m_isMultiplayer)
	{
		DEBUG_LOG(("-autoskirmish: '%s' is not a multiplayer map\n", mapName.str()));
		return;
	}

	Int numPlayers = numPlayersWanted;
	if (numPlayers > md->m_numPlayers)
	{
		DEBUG_LOG(("-autoskirmish: '%s' holds %d players, not %d\n", mapName.str(), md->m_numPlayers, numPlayers));
		numPlayers = md->m_numPlayers;
	}

	if (TheSkirmishGameInfo == NULL)
	{
		TheSkirmishGameInfo = NEW SkirmishGameInfo;
	}
	TheSkirmishGameInfo->init();
	TheSkirmishGameInfo->clearSlotList();
	TheSkirmishGameInfo->reset();
	TheSkirmishGameInfo->enterGame();

	/* Watching costs no seat.  GameLogic::startNewGame always adds a "ReplayObserver" side after
		 the slots, and PlayerList::newGame makes the first human side the local player - so a slot
		 list with nothing but AI in it leaves that observer holding the camera, exactly the way a
		 replay does.  Spending a slot on the observer instead would cost a bot, because MAX_SLOTS is
		 8 and that is also the most start positions a map has. */
	/* -side names a faction for a slot instead of letting populateRandomSideAndColor draw one.
		 Resolve every name before a slot list is built, and refuse the whole run on one nobody
		 recognises: falling back to a random draw would still produce a match, still produce numbers,
		 and quietly answer a different question than the one that was asked. */
	Int sideTemplate[ MAX_SLOTS ];
	for( Int s = 0; s < MAX_SLOTS; s++ )
	{
		sideTemplate[ s ] = PLAYERTEMPLATE_RANDOM;
		const AsciiString &sideName = TheGlobalData->m_autoSkirmishSide[ s ];
		if (sideName.isEmpty())
			continue;

		const Int templateIndex = ThePlayerTemplateStore->getTemplateNumByName( sideName );
		const Int pool = PlayerTemplateFromPreference( sideName );		// "Random:FactionAmerica,FactionGLA", as Skirmish.ini has it
		if (templateIndex < 0 && pool >= PLAYERTEMPLATE_RANDOM_POOL)
		{
			DEBUG_LOG(("-side: slot %d asks for '%s', which is not a player template\n",
								 s, sideName.str()));
			return;
		}
		sideTemplate[ s ] = templateIndex < 0 ? pool : templateIndex;
	}

	/* -takeover leaves the opponents' seats occupied but driverless. SLOT_TAKEOVER is written into
		 the slot list as an opponent, but startNewGame marks it playerIsHuman, so setPlayerType never
		 news an AIPlayer and nothing on that side thinks. A measurement wants that: an AI building and
		 attacking costs more of the frame than whatever is under test, and a different amount every
		 run. */
	const Bool takeover = TheGlobalData->m_autoSkirmishTakeover;

	/* A scenario names map coordinates, so it needs to know which corner each slot starts in.
		 populateRandomStartPosition leaves alone any slot that already has a position in range; the
		 draw stays random without -scenario so that every existing batch plays exactly what it
		 played before. */
	const Bool fixedStartPositions = !TheGlobalData->m_scenarioFile.isEmpty();

	const Bool observing = TheGlobalData->m_autoSkirmishObserver;
	// the name the skirmish menu would have put in the seat: the one saved there, else the machine's
	SkirmishPreferences preferences;
	const UnicodeString localName = preferences.getUserName();
	for( Int i = 0; i < numPlayers; i++ )
	{
		GameSlot slot;
		if (i == 0 && !observing)
		{
			slot.setState( SLOT_PLAYER, localName );
			slot.setName( localName );
			slot.setSkins( TankSkin_localLoadout() );		// -wearskins
		}
		else if (takeover && (TheGlobalData->m_autoSkirmishTakeoverSlots == 0 || (TheGlobalData->m_autoSkirmishTakeoverSlots & (1u << i)) != 0))
		{
			slot.setState( SLOT_TAKEOVER );
			// the one at the keyboard drives it, so it carries his name with its seat, not "Human"
			UnicodeString seatName;
			seatName.format( u"%ls %d", localName.str(), i + 1 );
			slot.setName( seatName );
		}
		else
		{
			// -aidiff2 gives the odd slots a different rung, so a batch can play one against another
			Int state = TheGlobalData->m_autoSkirmishAIState;
			if ((i & 1) && TheGlobalData->m_autoSkirmishAIStateOdd != 0)
				state = TheGlobalData->m_autoSkirmishAIStateOdd;
			// -airating and -airating2 the same way, over the rung: the seat takes the nearest rung, and the
			// rating goes in the slot only when it is not that rung's anchor
			Int rating = TheGlobalData->m_autoSkirmishRating;	// hundredths
			if ((i & 1) && TheGlobalData->m_autoSkirmishRatingOdd != AI_RATING_NONE)
				rating = TheGlobalData->m_autoSkirmishRatingOdd;
			// -seatrating names one seat's, over both
			if (TheGlobalData->m_autoSkirmishSeatRating[ i ] != AI_RATING_NONE)
				rating = TheGlobalData->m_autoSkirmishSeatRating[ i ];
			if (rating != AI_RATING_NONE)
			{
				static const SlotState RUNG_STATES[ AISKILL_COUNT ] = { SLOT_EASY_AI, SLOT_MED_AI, SLOT_BRUTAL_AI };
				const AISkillLevel rung = aiSkillOfRating( aiRatingFromHundredths( rating ) );
				state = RUNG_STATES[ rung ];
				if (rating == aiRatingToHundredths( aiRatingOfSkill( rung ) ))
					rating = AI_RATING_NONE;
			}
			slot.setState( (SlotState)state );
			slot.setAIRating( rating );	// after setState, which drops a rating on a change of state
			slot.setAIPersonality( TheGlobalData->autoSkirmishPersona( i ) );
			if (TheGlobalData->m_autoSkirmishSeatName[ i ].isNotEmpty())
			{
				UnicodeString seatName;
				seatName.translate( TheGlobalData->m_autoSkirmishSeatName[ i ] );
				slot.setName( seatName );
			}
		}
		slot.setPlayerTemplate( sideTemplate[ i ] );
		slot.setColor( -1 );			// -1 is "random" to populateRandomSideAndColor
		slot.setStartPos( fixedStartPositions ? i : -1 );		// and -1 to populateRandomStartPosition
		/* -teams splits the lobby into allied blocks: with eight players and two teams the first
			 four are team 0 and the rest team 1, the way the lobby numbers them. GameLogic's own
			 alliance pass reads the slot's team number and does the rest. Without it every slot is
			 -1, which is "no team", and everybody fights everybody. */
		Int teamNumber = -1;
		const Int teams = TheGlobalData->m_autoSkirmishTeams;
		if (teams > 1 && numPlayers >= teams)
		{
			const Int perTeam = (numPlayers + teams - 1) / teams;
			teamNumber = i / perTeam;
			if (teamNumber >= teams)
				teamNumber = teams - 1;		// an uneven split puts the remainder on the last team
		}
		if (TheGlobalData->m_autoSkirmishTeam[ i ] != AUTO_SKIRMISH_TEAM_UNSET)
			teamNumber = TheGlobalData->m_autoSkirmishTeam[ i ];
		slot.setTeamNumber( teamNumber );
		slot.setHandicap( TheGlobalData->m_autoSkirmishHandicap[ i ] );
		TheSkirmishGameInfo->setSlot( i, slot );
	}
	GameInfoSeatUnitsFromCommandLine( TheSkirmishGameInfo );
	TheSkirmishGameInfo->setLocalIP( TheSkirmishGameInfo->getSlot(0)->getIP() );
	TheSkirmishGameInfo->setMap( mapName );
	// set on the game rather than on GameLogic, so the replay's header carries it like a lobby's would
	TheSkirmishGameInfo->setIncomeSharing( TheGlobalData->m_incomeSharing );
	TheSkirmishGameInfo->setTechRespawn( TheGlobalData->m_techRespawn );
	TheSkirmishGameInfo->setSupplyPileLimit( TheGlobalData->m_supplyPileLimit );
	TheSkirmishGameInfo->setStartShrouded( TheGlobalData->m_startShrouded );
	TheSkirmishGameInfo->setDayNight( TheGlobalData->m_dayNight );
	// -nosupplyregrow: the Supply Regrow box off for an -autoskirmish run; the replay's header carries it as RG=0
	TheSkirmishGameInfo->setSupplyRegrow( findEarlyCommandLineOption( L"-nosupplyregrow" ) == NULL );
	// -extremeai: the Extreme AI box for an -autoskirmish run, the computers' income bonus; without it the
	// replay's header carries EX=0
	TheSkirmishGameInfo->setExtremeAI( findEarlyCommandLineOption( L"-extremeai" ) != NULL );
	// -fearlessai: the Fearless AI box for an -autoskirmish run; the replay's header carries it as FA=1
	TheSkirmishGameInfo->setFearlessAI( findEarlyCommandLineOption( L"-fearlessai" ) != NULL );
	// -noautotunnel and -nounitrepeat: those two boxes off for an -autoskirmish run; the header carries AT=0 and UR=0
	TheSkirmishGameInfo->setAutoTunneling( findEarlyCommandLineOption( L"-noautotunnel" ) == NULL );
	TheSkirmishGameInfo->setUnitRepeat( findEarlyCommandLineOption( L"-nounitrepeat" ) == NULL );
	// -lateincomecap: the Late Income Cap box for an -autoskirmish run; the replay's header carries it as LI=1
	TheSkirmishGameInfo->setLateIncomeCap( findEarlyCommandLineOption( L"-lateincomecap" ) != NULL );
	// -noaisurrender: the AI Surrender box off for an -autoskirmish run, so no computer concedes; the
	// replay's header carries it as AS=0
	TheSkirmishGameInfo->setAISurrender( findEarlyCommandLineOption( L"-noaisurrender" ) == NULL );
	// -dsmixed: Direct Strike's Mixed box for an -autoskirmish run; the replay's header carries it as MX
	TheSkirmishGameInfo->setDirectStrikeMixed( findEarlyCommandLineOption( L"-dsmixed" ) != NULL );
	// -aodlevel <0..6>: Art of Defense's difficulty for an -autoskirmish run, Easy without it; the replay's header carries it as AL
	char aodLevel[ 16 ];
	TheSkirmishGameInfo->setAodLevel( findEarlyCommandLineValue( L"-aodlevel", aodLevel, sizeof( aodLevel ) ) ? Aod_clampLevel( atoi( aodLevel ) ) : AOD_LEVEL_EASY );
	// -kothtarget <300|600|1000|2000> and -kothminutes <0|30|60|90>: King of the Hill's room rules for an -autoskirmish
	// run, the room's defaults without them; the replay's header carries them as KS and KM
	char kothValue[ 16 ];
	TheSkirmishGameInfo->setKothTarget( findEarlyCommandLineValue( L"-kothtarget", kothValue, sizeof( kothValue ) ) ? Koth_clampTarget( atoi( kothValue ) ) : (Int)KOTH_TARGET_ROOM );
	TheSkirmishGameInfo->setKothMinutes( findEarlyCommandLineValue( L"-kothminutes", kothValue, sizeof( kothValue ) ) ? Koth_clampMinutes( atoi( kothValue ) ) : (Int)KOTH_MINUTES_ROOM );
	// -dmtarget <200|500|1000|2000> makes an -autoskirmish run a Deathmatch on its map, -dmminutes <0|30|60|90> its limit;
	// the replay's header carries them as DM and DL
	TheSkirmishGameInfo->setDeathmatchTarget( findEarlyCommandLineValue( L"-dmtarget", kothValue, sizeof( kothValue ) ) ? Deathmatch_clampTarget( atoi( kothValue ) ) : 0 );
	TheSkirmishGameInfo->setDeathmatchMinutes( findEarlyCommandLineValue( L"-dmminutes", kothValue, sizeof( kothValue ) ) ? Deathmatch_clampMinutes( atoi( kothValue ) ) : (Int)DEATHMATCH_MINUTES_ROOM );
	TheSkirmishGameInfo->setSuperweaponRestriction( (UnsignedShort)TheGlobalData->m_superweapons );
	TheSkirmishGameInfo->setGameSpeedPercent( ClampPlayerGameSpeedPercent( TheGlobalData->m_autoSkirmishGameSpeedPercent ) );	// a room's slow pick is no skirmish speed
	if (TheGlobalData->m_startingCash > 0)
	{
		Money cash;
		cash.deposit( (UnsignedInt)TheGlobalData->m_startingCash, FALSE );
		TheSkirmishGameInfo->setStartingCash( cash );
	}

	/* -seed makes the whole run repeatable: the seed drives the factions, the colours, the start
		 positions and every logic random draw after them, so the same command line replays the same
		 match. */
	const Int seed = (TheGlobalData->m_fixedSeed >= 0) ? TheGlobalData->m_fixedSeed : Clock_Milliseconds_Coarse();
	TheSkirmishGameInfo->setSeed( seed );
	TheSkirmishGameInfo->startGame( 0 );

	TheWritableGlobalData->m_shellMapOn = FALSE;
	TheWritableGlobalData->m_playIntro = FALSE;

	/* The rates reallyDoStart() passes: -fps for the ticks a second, the lobby's game speed (-gamespeed)
		 for the game time of a tick.  -noFPSLimit deliberately does not appear here - it uncaps the
		 renderer, not the simulation. */
	const Int maxFPS = GameEngine_matchFramesPerSecond();

	InitRandom( seed );
	GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
	msg->appendIntegerArgument( GAME_SKIRMISH );
	msg->appendIntegerArgument( DIFFICULTY_NORMAL );
	msg->appendIntegerArgument( 0 );
	GameEngine_appendNewGameRates( msg, TheSkirmishGameInfo->getGameSpeedPercent() );

	DEBUG_LOG(("-autoskirmish: %d slots on '%s', seed %d, starting cash %u, %d fps at game speed %d, %s%s%s\n",
		numPlayers, mapName.str(), seed, TheSkirmishGameInfo->getStartingCash().countMoney(), maxFPS,
		TheSkirmishGameInfo->getGameSpeedPercent(),
		observing ? "every slot AI, watching from the free camera" : "slot 0 is the local player",
		takeover ? ", seats driverless" : "",
		fixedStartPositions ? ", start positions fixed to slot order" : ""));
}

/** -----------------------------------------------------------------------------------------------
 * The same door, for -control's "skirmish" command.  The player count is a parameter rather than
 * the global that -autoskirmish sets, because that global is also what marks a run unattended: a
 * match somebody is driving down a socket has to stay up when it ends, not write its numbers out
 * and quit.
 */
void GameEngine_startSkirmish( Int numPlayers )
{
	startAutoSkirmish( numPlayers );
}

/** -----------------------------------------------------------------------------------------------
 * -netgame <ip>[,<ip>...] -netslot <n>: play a LAN game against those addresses, with the slot
 * list, the map and the seed coming from the command line instead of from the lobby.  Same job as
 * startAutoSkirmish() one level up, and the same restriction: the map has to be a multiplayer map
 * that is already in the cache on every machine, because nothing is transferred.
 *
 * Every copy has to be given the same list in the same order and its own -netslot, and the seed
 * has to match too - the factions, the colours and the start positions are all drawn from it, and
 * two machines that disagree about them desync on the first frame.
 */
static void startAutoNetGame( void )
{
	// -coop / -coopchallenge: the mission names the map, which is no multiplayer map and seats any count
	const Bool coop = TheGlobalData->m_coopKind != GameInfo::COOP_KIND_NONE;
	AsciiString mapName = TheGlobalData->m_mapName;
	if (coop)
	{
		mapName = GameLogic_setUpCoopMission( TheGlobalData->m_coopKind, TheGlobalData->m_coopCampaign,
			TheGlobalData->m_coopMission, TheGlobalData->m_coopDifficulty, TheGlobalData->m_coopGeneral );
	}
	if (mapName.isEmpty())
	{
		DEBUG_LOG(("-netgame: no -map was given, or -coop named no mission\n"));
		return;
	}

	const MapMetaData *md = TheMapCache->findMap( mapName );
	if (md == NULL)
	{
		DEBUG_LOG(("-netgame: '%s' is not in the map cache\n", mapName.str()));
		return;
	}
	if (!md->m_isMultiplayer && !coop)
	{
		DEBUG_LOG(("-netgame: '%s' is not a multiplayer map\n", mapName.str()));
		return;
	}

	UnsignedInt slotIPs[ MAX_SLOTS ];
	Int numSlots = ResolveHostList( TheGlobalData->m_netGameHosts, slotIPs, MAX_SLOTS );
	if (numSlots < 2)
	{
		DEBUG_LOG(("-netgame: '%s' is not a list of 2 to %d addresses\n",
			TheGlobalData->m_netGameHosts.str(), MAX_SLOTS));
		return;
	}

	const Int numSeats = numSlots + TheGlobalData->m_netGameAISlots;
	if ((numSeats > md->m_numPlayers && !coop) || numSeats > MAX_SLOTS)
	{
		DEBUG_LOG(("-netgame: '%s' holds %d players, not %d\n", mapName.str(), md->m_numPlayers, numSeats));
		return;
	}

	/* The seed is what the host would have picked and sent round, so it has to be given here - an
		 unseeded network game is one that disagrees with itself. */
	if (TheGlobalData->m_fixedSeed < 0)
	{
		DEBUG_LOG(("-netgame: needs a -seed, and the same one on every machine\n"));
		return;
	}

	if (TheLAN == NULL)
		TheLAN = NEW LANAPI();

	const Bool started = TheLAN->StartAutomatedGame( mapName, TheGlobalData->m_fixedSeed, slotIPs, numSlots,
		TheGlobalData->m_netGameLocalSlot );
	TheWritableGlobalData->m_netGameStarted = TRUE;
	// the MSG_NEW_GAME it queued runs on a later pass, so the room is a co-op one by the time the logic reads it
	if (started && coop)
	{
		TheLAN->GetMyGame()->setCoop( TheGlobalData->m_coopKind, TheGlobalData->m_coopCampaign,
			TheGlobalData->m_coopMission, TheGlobalData->m_coopDifficulty, TheGlobalData->m_coopGeneral );
	}
	// -captain: each -teams team plays one side, its first seat's (CAPTAIN-MODE.md); every copy is given it alike
	if (started && !coop && findEarlyCommandLineOption( L"-captain" ) != NULL)
		TheLAN->GetMyGame()->setCaptain( TRUE );
	// -smallmap: a builder each, no supply, derricks for income (SMALL-MAP-MODE.md), on whatever map -map names
	if (started && !coop && findEarlyCommandLineOption( L"-smallmap" ) != NULL)
		TheLAN->GetMyGame()->setSmallMap( TRUE );
	// -dmtarget and -dmminutes: a Deathmatch on the -map, every copy given the same line
	char deathmatchValue[ 16 ];
	if (started && !coop && findEarlyCommandLineValue( L"-dmtarget", deathmatchValue, sizeof( deathmatchValue ) ))
	{
		TheLAN->GetMyGame()->setDeathmatchTarget( Deathmatch_clampTarget( atoi( deathmatchValue ) ) );
		TheLAN->GetMyGame()->setDeathmatchMinutes( findEarlyCommandLineValue( L"-dmminutes", deathmatchValue, sizeof( deathmatchValue ) )
			? Deathmatch_clampMinutes( atoi( deathmatchValue ) ) : (Int)DEATHMATCH_MINUTES_ROOM );
	}

	/* -rejoin <file> plays the match from a replay on this disk, -rejoinfrom <slot> from the one that seat
		 sends once the room has taken this seat back.  A refused replay would start the match from frame 0
		 against seats that are far into it. */
	if (started && (TheGlobalData->m_rejoinReplay.isNotEmpty() || TheGlobalData->m_rejoinFromSlot >= 0))
	{
		AsciiString path = TheGlobalData->m_rejoinReplay;
		Int from = MAX_SLOTS;
		if (TheGlobalData->m_rejoinFromSlot >= 0)
		{
			from = TheGlobalData->m_rejoinFromSlot;
			TheFileSystem->createDirectory( TheRecorder->getReplayDir() );
			path.format( "%srejoin.rep", TheRecorder->getReplayDir().str() );
		}
		if (!TheNetwork->startRejoin( path, from ))
		{
			DEBUG_LOG(("-rejoin: cannot come back from '%s', quitting\n", path.str()));
			TheGameEngine->setQuitting( TRUE );
		}
	}
}

/** -----------------------------------------------------------------------------------------------
 * The same door, for -control's "netagain": a second -netgame match in the same process, on the
 * same slot list and seed, once the first is cleared.  A test route for what a match leaves behind.
 */
void GameEngine_startNetGame( void )
{
	startAutoNetGame();
}

/// "IntroMovies = yes" in Options.ini: EA's logo and the reel after it, as the game opened in 2003
static Bool wantsIntroMovies( void )
{
	OptionPreferences saved;
	const OptionPreferences::const_iterator wanted = saved.find( "IntroMovies" );
	return wanted != saved.end() && wanted->second.compareNoCase( "yes" ) == 0;
}

/** -----------------------------------------------------------------------------------------------
 * Initialize the game engine by initializing the GameLogic and GameClient.
 */
void GameEngine::init( void ) {} /// @todo: I changed this to take argc & argv so we can parse those after the GDF is loaded.  We need to rethink this immediately as it is a nasty hack
void GameEngine::init( int argc, char *argv[] )
{
	installThrowRecorder();
	try {
		//create an INI object to use for loading stuff
		INI ini;

#ifdef DEBUG_LOGGING
		if (TheVersion)
		{
			DEBUG_LOG(("================================================================================\n"));
	#if defined _DEBUG
			const char *buildType = "Debug";
	#elif defined _INTERNAL
			const char *buildType = "Internal";
	#else
			const char *buildType = "Release";
	#endif
			DEBUG_LOG(("Generals version %s (%s)\n", TheVersion->getAsciiVersion().str(), buildType));
			DEBUG_LOG(("Build date: %s\n", TheVersion->getAsciiBuildTime().str()));
			DEBUG_LOG(("Build location: %s\n", TheVersion->getAsciiBuildLocation().str()));
			DEBUG_LOG(("Built by: %s\n", TheVersion->getAsciiBuildUser().str()));
			DEBUG_LOG(("================================================================================\n"));
		}
#endif

	#if defined(PERF_TIMERS) || defined(DUMP_PERF_STATS)
		DEBUG_LOG(("Calculating CPU frequency for performance timers.\n"));
		InitPrecisionTimer();
	#endif
	#ifdef PERF_TIMERS
		PerfGather::initPerfDump("AAAPerfStats", PerfGather::PERF_NETTIME);
	#endif




	#ifdef DUMP_PERF_STATS////////////////////////////////////////////////////////////
	__int64 startTime64;//////////////////////////////////////////////////////////////
	__int64 endTime64,freq64;///////////////////////////////////////////////////////////
	GetPrecisionTimerTicksPerSec(&freq64);///////////////////////////////////////////////
	GetPrecisionTimer(&startTime64);////////////////////////////////////////////////////
  char Buf[256];//////////////////////////////////////////////////////////////////////
	#endif//////////////////////////////////////////////////////////////////////////////
		
		m_maxFPS = DEFAULT_MAX_FPS;

		/* THREADING-ROADMAP.md 3.1.  Started before anything can fork and joined in ~GameEngine.
			 Costs one thread per spare core sitting on a semaphore until something uses it. */
		JobSystem::init();

		// LOGIC-THREAD.md phase 1: the thread the ticks run on, always.
		LogicThread::init();

		TheSubsystemList = MSGNEW("GameEngineSubsystem") SubsystemInterfaceList;
		
		TheSubsystemList->addSubsystem(this);

		// initialize the random number system
		InitRandom();

		// Create the low-level file system interface
		TheFileSystem = createFileSystem();

		// not part of the subsystem list, because it should normally never be reset!
		TheNameKeyGenerator = MSGNEW("GameEngineSubsystem") NameKeyGenerator;
		TheNameKeyGenerator->init();


    	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheNameKeyGenerator  = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		// not part of the subsystem list, because it should normally never be reset!
		TheCommandList = MSGNEW("GameEngineSubsystem") CommandList;
		TheCommandList->init();

    	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheCommandList  = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		XferCRC xferCRC;
		xferCRC.open("lightCRC");


		initSubsystem(TheLocalFileSystem, "TheLocalFileSystem", createLocalFileSystem(), NULL);

		//Kris: Patch 1.01 - November 17, 2003
		//I was unable to resolve the RTPatch method of deleting a shipped file. English, Chinese, and Korean
		//SKU's shipped with two INIZH.big files. One properly in the Run directory and the other in Run\INI\Data.
		//We need to toast the latter in order for the game to patch properly.
		// (C1: moved here from just after createFileSystem, to go through TheLocalFileSystem; nothing
		// between the two places touched the file, and the archives still mount after it is gone.)
		TheLocalFileSystem->deleteFile( "Data\\INI\\INIZH.big" );


    	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheLocalFileSystem  = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		initSubsystem(TheArchiveFileSystem, "TheArchiveFileSystem", createArchiveFileSystem(), NULL); // this MUST come after TheLocalFileSystem creation

    	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheArchiveFileSystem  = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		// Every INI below comes out of INIZH.big beside the exe.  Started anywhere else, the unzipped
		// package folder being the usual place, the first of them failed to open and the player got
		// EA's "viruses, overheated hardware" box, which names nothing they can act on.
		if (!TheFileSystem->doesFileExist("Data\\INI\\Default\\GameData.ini"))
		{
			const AsciiString currentDirectory = TheLocalFileSystem->getCurrentDirectory();
			const Char *gameDirectory = currentDirectory.str();
			DEBUG_LOG(("GameEngine::init - Data\\INI\\Default\\GameData.ini is in no archive under %s\n", gameDirectory));

			AsciiString message;
			message.format("Zero Hour's game files are not in\n\n%s\n\nThis generals.exe has to be in the Zero Hour folder, the one with INIZH.big in it. Run install.bat from the zip instead of starting the game in the folder it was unzipped to.", gameDirectory);
			MessageBoxWrapper( message.str(), "Command & Conquer Generals Zero Hour", MSGBOX_OK | MSGBOX_TASKMODAL | MSGBOX_ICONERROR );
			_exit(1);
		}

		// The water and most of the ground are the base game's, in its Textures.big and Terrain.big.
		// Without them the game still starts, onto a shell map of magenta water and black hills.
		if (!TheFileSystem->doesFileExist("Art\\Textures\\TWWater01.dds"))
		{
			DEBUG_LOG(("GameEngine::init - Art\\Textures\\TWWater01.dds is in no archive, the base game's are missing\n"));

			MessageBoxWrapper( "The original Generals game files are missing.\n\nZero Hour needs them next to it: a Steam install keeps them in the ZH_Generals folder beside generals.exe, with Textures.big and Terrain.big among them. Verify the game's files in Steam, or reinstall Command & Conquer Generals.", "Command & Conquer Generals Zero Hour", MSGBOX_OK | MSGBOX_TASKMODAL | MSGBOX_ICONERROR );
			_exit(1);
		}

		// The first place the archives can answer it, and before anything builds a path under
		// Data\<language>: GlobalLanguage, GameText, the CommandMap, speech and localized art all ask after this.
		{
			AsciiString registryLanguage = GetRegistryLanguage();
			AsciiString named;
			if (!GetStringFromRegistry( "", "Language", named ))
			{
				const AsciiString shipped = TheFileSystem->zeroHourLanguage();
				if (!shipped.isEmpty())
					registryLanguage = shipped;
			}
			const AsciiString language = TheFileSystem->installedLanguage( registryLanguage );
			if (language.isEmpty())
			{
				DEBUG_LOG(("GameEngine::init - no Data\\<language>\\Language.ini in any archive\n"));

				MessageBoxWrapper( "Zero Hour's language files are missing: no Language.ini was found for any language.\n\nVerify the game's files in Steam, or reinstall Command & Conquer Generals Zero Hour.", "Command & Conquer Generals Zero Hour", MSGBOX_OK | MSGBOX_TASKMODAL | MSGBOX_ICONERROR );
				_exit(1);
			}
			if (language.compareNoCase( registryLanguage ) != 0)
				DEBUG_LOG(("GameEngine::init - Language=%s has no Data\\%s\\Language.ini, using %s\n",
					registryLanguage.str(), registryLanguage.str(), language.str()));
			if (language.compareNoCase( GetRegistryLanguage() ) != 0)
				SetRegistryLanguage( language );
		}

		initSubsystem(TheWritableGlobalData, "TheWritableGlobalData", MSGNEW("GameEngineSubsystem") GlobalData(), &xferCRC, "Data\\INI\\Default\\GameData.ini", "Data\\INI\\GameData.ini");


	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After  TheWritableGlobalData = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////



	#if defined(_DEBUG) || defined(_INTERNAL)
		// If we're in Debug or Internal, load the Debug info as well.
		ini.load( AsciiString( "Data\\INI\\GameDataDebug.ini" ), INI_LOAD_OVERWRITE, NULL );
	#endif
		
		// special-case: parse command-line parameters after loading global data
		parseCommandLine(argc, argv);

		// Online login sends the sha256 of every install file the game reads.  The first start on a machine
		// reads them all (13.7 GB here), so it runs beside the rest of init; a headless run never signs in.
		if (!TheGlobalData->m_headless)
			InstallFiles_start();

		// doesn't require resets so just create a single instance here.
		TheGameLODManager = MSGNEW("GameEngineSubsystem") GameLODManager;
		TheGameLODManager->init();
		
		// after parsing the command line, we may want to perform dds stuff. Do that here.
		if (TheGlobalData->m_shouldUpdateTGAToDDS) {
			// update any out of date targas here.
			updateTGAtoDDS();
		}

		// read the water settings from INI (must do prior to initing GameClient, apparently)
		ini.load( AsciiString( "Data\\INI\\Default\\Water.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		ini.load( AsciiString( "Data\\INI\\Water.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		// Visual material rules have their own parser, shared with the standalone preview.
		// They do not change gameplay state or the legacy map WaterTransparency values.
#if ZH_MODERN_WATER
		loadModernWaterSettings();
#endif
		ini.load( AsciiString( "Data\\INI\\Default\\Weather.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		ini.load( AsciiString( "Data\\INI\\Weather.ini" ), INI_LOAD_OVERWRITE, &xferCRC );



	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After water INI's = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


#ifdef DEBUG_CRC
		initSubsystem(TheDeepCRCSanityCheck, "TheDeepCRCSanityCheck", MSGNEW("GameEngineSubystem") DeepCRCSanityCheck, NULL, NULL, NULL, NULL);
#endif // DEBUG_CRC
		initSubsystem(TheGameText, "TheGameText", CreateGameTextInterface(), NULL);

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheGameText = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		// -modfactions: which names each mod defines, read before any of its files load
		if (TheGlobalData->m_modFactions)
			TheModNamespace.scanMods();
		initFactionSubsystem(TheScienceStore,"TheScienceStore", MSGNEW("GameEngineSubsystem") ScienceStore(), &xferCRC, "Data\\INI\\Default\\Science.ini", "Data\\INI\\Science.ini");
		// A name EA already defined is edited in place and only the fields written here change; a new name is added
		ini.load( AsciiString( "Data\\INI\\ScienceReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		initSubsystem(TheMultiplayerSettings,"TheMultiplayerSettings", MSGNEW("GameEngineSubsystem") MultiplayerSettings(), &xferCRC, "Data\\INI\\Default\\Multiplayer.ini", "Data\\INI\\Multiplayer.ini");
		// The fork's player colours, after EA's eight (or a mod's own list)
		ini.load( AsciiString( "Data\\INI\\MultiplayerReforged.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		initSubsystem(TheTerrainTypes,"TheTerrainTypes", MSGNEW("GameEngineSubsystem") TerrainTypeCollection(), &xferCRC, "Data\\INI\\Default\\Terrain.ini", "Data\\INI\\Terrain.ini");
		initSubsystem(TheTerrainRoads,"TheTerrainRoads", MSGNEW("GameEngineSubsystem") TerrainRoadCollection(), &xferCRC, "Data\\INI\\Default\\Roads.ini", "Data\\INI\\Roads.ini");
		initSubsystem(TheGlobalLanguageData,"TheGlobalLanguageData",MSGNEW("GameEngineSubsystem") GlobalLanguage, NULL); // must be before the game text
		initSubsystem(TheCDManager,"TheCDManager", CreateCDManager(), NULL);
	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheCDManager = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////
		initSubsystem(TheAudio,"TheAudio", createAudioManager(), NULL);
		// Whether this run can make a sound, in its log: a device handle exists only if the audio manager
		// went on to open one, which it does not do with audio off (-noaudio, -headless, and off Windows a
		// hidden window or -offscreen).
		if (!TheGlobalData->m_audioOn)
			DEBUG_LOG(("TheAudio: audio off, no device opened\n"));
		else
			DEBUG_LOG(("TheAudio: audio on, %s\n", TheAudio->getDevice() == NULL ? "no device (none could be opened), nothing is heard"
				: TheGlobalData->m_wavEndFrame > 0 ? "no output device: the -wav mix runs offline on the logic clock, into the file only"
				: "output device open"));
		//
		// Missing music used to end the process here, with setQuitting and not one word anywhere: the
		// game started, the window appeared for a moment and it closed again.  A player who deleted
		// Music.big to save space, or a mod that ships without music, got that and no way to find out
		// why.  Music is not a thing the game needs to run - the audio manager already plays nothing
		// when it has nothing - so say so in the log and carry on.
		//
		if (!TheAudio->isMusicAlreadyLoaded())
			DEBUG_LOG(("No music track was found - the game runs without music. Check that Music.big is next to the exe.\n"));

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheAudio = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		initSubsystem(TheFunctionLexicon,"TheFunctionLexicon", createFunctionLexicon(), NULL);
		initSubsystem(TheModuleFactory,"TheModuleFactory", createModuleFactory(), NULL);
		initSubsystem(TheMessageStream,"TheMessageStream", createMessageStream(), NULL);
		initSubsystem(TheSidesList,"TheSidesList", MSGNEW("GameEngineSubsystem") SidesList(), NULL);
		initSubsystem(TheCaveSystem,"TheCaveSystem", MSGNEW("GameEngineSubsystem") CaveSystem(), NULL);
		// -modfactions: each mod's own Rank.ini, the table its factions climb (RankInfoStore::getRankInfo)
		initFactionSubsystem(TheRankInfoStore,"TheRankInfoStore", MSGNEW("GameEngineSubsystem") RankInfoStore(), &xferCRC, NULL, "Data\\INI\\Rank.ini");
		// Ranks 6 to 10, the talent ranks, appended after EA's five; an existing rank is edited in place
		ini.load( AsciiString( "Data\\INI\\RankReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		initFactionSubsystem(ThePlayerTemplateStore,"ThePlayerTemplateStore", MSGNEW("GameEngineSubsystem") PlayerTemplateStore(), &xferCRC, "Data\\INI\\Default\\PlayerTemplate.ini", "Data\\INI\\PlayerTemplate.ini");
		// The fork's own factions: a new name is added after EA's, an existing one is edited in place
		ini.load( AsciiString( "Data\\INI\\PlayerTemplateReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		initSubsystem(TheParticleSystemManager,"TheParticleSystemManager", createParticleSystemManager(), NULL);

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheParticleSystemManager = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////
    
    
		initFactionSubsystem(TheFXListStore,"TheFXListStore", MSGNEW("GameEngineSubsystem") FXListStore(), &xferCRC, "Data\\INI\\Default\\FXList.ini", "Data\\INI\\FXList.ini");
		/* The fork's own detonation light, on top of EA's list.  It is a separate file rather than a
			 loose copy of FXList.ini because a loose copy shadows the whole 190K shipped file: it goes
			 stale against every patch, it cannot be reviewed, and - since it lands in the INI CRC below -
			 it silently refuses every multiplayer join from a machine that does not have the same one. */
		TheFXListStore->setClassicDropsBlocks( TheGlobalData->m_classicGraphics );
		ini.load( AsciiString( "Data\\INI\\FXListReforged.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		TheFXListStore->setClassicDropsBlocks( FALSE );
		initFactionSubsystem(TheWeaponStore,"TheWeaponStore", MSGNEW("GameEngineSubsystem") WeaponStore(), &xferCRC, NULL, "Data\\INI\\Weapon.ini");
		/* Weapons of the fork's own that BalanceReforged.ini hands out.  It cannot add one, and borrowing
			 one of EA's that nothing fires broke under a mod whose Weapon.ini leaves it out (Contra's Paladin
			 found no infantry laser and crashed); a new name here exists whatever Weapon.ini loaded. */
		ini.load( AsciiString( "Data\\INI\\WeaponReforged.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		// -modfactions: what the weapon bonuses are worth to each mod's units (WeaponStore::parseModWeaponBonuses)
		INI::loadModPasses( "Data\\INI\\GameData.ini", &xferCRC );
		initFactionSubsystem(TheObjectCreationListStore,"TheObjectCreationListStore", MSGNEW("GameEngineSubsystem") ObjectCreationListStore(), &xferCRC, "Data\\INI\\Default\\ObjectCreationList.ini", "Data\\INI\\ObjectCreationList.ini");
		/* Lists EA left out or got wrong, before any object names one: a list parsed again is cleared
			 and replaced whole, and a new name is simply added. */
		ini.load( AsciiString( "Data\\INI\\ObjectCreationListReforged.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		initFactionSubsystem(TheLocomotorStore,"TheLocomotorStore", MSGNEW("GameEngineSubsystem") LocomotorStore(), &xferCRC, NULL, "Data\\INI\\Locomotor.ini");
		initFactionSubsystem(TheSpecialPowerStore,"TheSpecialPowerStore", MSGNEW("GameEngineSubsystem") SpecialPowerStore(), &xferCRC, "Data\\INI\\Default\\SpecialPower.ini", "Data\\INI\\SpecialPower.ini");
		/* Powers edited in place (a scan Frenzy should not give) and the Demolitions General's own
			 Rebel Ambush, before any object names one. */
		ini.load( AsciiString( "Data\\INI\\SpecialPowerReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		initFactionSubsystem(TheDamageFXStore,"TheDamageFXStore", MSGNEW("GameEngineSubsystem") DamageFXStore(), &xferCRC, NULL, "Data\\INI\\DamageFX.ini");
		initFactionSubsystem(TheArmorStore,"TheArmorStore", MSGNEW("GameEngineSubsystem") ArmorStore(), &xferCRC, NULL, "Data\\INI\\Armor.ini");
		// Armours of the fork's own that BalanceReforged.ini hands out and cannot add, as with WeaponReforged.ini
		ini.load( AsciiString( "Data\\INI\\ArmorReforged.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		initSubsystem(TheBuildAssistant,"TheBuildAssistant", MSGNEW("GameEngineSubsystem") BuildAssistant, NULL);


	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheBuildAssistant = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////



		initFactionSubsystem(TheThingFactory,"TheThingFactory", createThingFactory(), &xferCRC, "Data\\INI\\Default\\Object.ini", NULL, "Data\\INI\\Object");
		/* The fork's balance, written over EA's numbers after every object, weapon and armor exists.
			 MULTIFILE edits a template in place and leaves every field the file does not name as EA
			 wrote it, so the file holds the changes and nothing else; an Armor block still replaces
			 that armor whole.  It is in the INI CRC like the files it edits. */
		ini.load( AsciiString( "Data\\INI\\BalanceReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		/* Mistakes in EA's data for the nine generals, patched the same way: a copy that missed the
			 original's change, a wrong faction's sound, an icon naming an upgrade that does not exist. */
		ini.load( AsciiString( "Data\\INI\\FixesReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		// Small Map's buildable derrick, an ObjectReskin of EA's (SMALL-MAP-MODE.md)
		ini.load( AsciiString( "Data\\INI\\SmallMapReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		// The general's talents, ranks 6 to 10: each card a science and whatever it grants
		ini.load( AsciiString( "Data\\INI\\TalentsReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		/* The Apocalypse mode's zombies, their locomotors and weapons: every name new, so OVERWRITE,
			 which MULTIFILE would refuse for an object that is not a reskin. */
		ini.load( AsciiString( "Data\\INI\\ApocalypseReforged.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		/* Art of Defense's resistances, armours only its director lays over a wave unit's own (AodDirector::resistShare):
			 new names, so OVERWRITE, which MULTIFILE would drop as patches of armours never defined. */
		ini.load( AsciiString( "Data\\INI\\AodReforged.ini" ), INI_LOAD_OVERWRITE, &xferCRC );
		TheArmorStore->linkMods( TheGlobalData->m_modFactions ? (Int)TheGlobalData->m_mods.size() : 0 );

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheThingFactory = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////
    
    
		initFactionSubsystem(TheUpgradeCenter,"TheUpgradeCenter", MSGNEW("GameEngineSubsystem") UpgradeCenter, &xferCRC, "Data\\INI\\Default\\Upgrade.ini", "Data\\INI\\Upgrade.ini");
		// An upgrade parsed again is edited in place, so this file names only what changes
		ini.load( AsciiString( "Data\\INI\\UpgradeReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		/* Command buttons and sets, which the AI, the scripts and the build checks read: logic's, so
			 before the client and the logic (LOGIC-THREAD.md phase 2, M2).  A button names objects,
			 upgrades and special powers, so after them; the INI CRC takes the files at the end. */
		initSubsystem(TheCommandStore,"TheCommandStore", MSGNEW("GameEngineSubsystem") CommandStore, NULL);
		// Online players' unit skins (TankSkin.h): drawing only, so outside the INI checksum
		ini.load( AsciiString( "Data\\INI\\SkinsReforged.ini" ), INI_LOAD_OVERWRITE, NULL );
		initSubsystem(TheGameClient,"TheGameClient", createGameClient(), NULL);


	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheGameClient = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////

	
		initSubsystem(TheAI,"TheAI", MSGNEW("GameEngineSubsystem") AI(), &xferCRC,  "Data\\INI\\Default\\AIData.ini", "Data\\INI\\AIData.ini");
		/* -modfactions: each mod's sides' build lists and skill sets, under "M<n>~<side>".  Unlike the
			 other faction files this one reads the mod's Default\ copy too: ShockWave and The End of Days
			 keep their whole AIData there, as retail does, and End of Days' AIData.ini is an empty block. */
		INI::loadModPasses( "Data\\INI\\Default\\AIData.ini", &xferCRC );
		INI::loadModPasses( "Data\\INI\\AIData.ini", &xferCRC );
		// SideInfo and SkirmishBuildList for the fork's factions: a side named again is edited, a new one added
		ini.load( AsciiString( "Data\\INI\\AIDataReforged.ini" ), INI_LOAD_MULTIFILE, &xferCRC );
		initSubsystem(TheGameLogic,"TheGameLogic", createGameLogic(), NULL);
		initSubsystem(TheTeamFactory,"TheTeamFactory", MSGNEW("GameEngineSubsystem") TeamFactory(), NULL);
		initFactionSubsystem(TheCrateSystem,"TheCrateSystem", MSGNEW("GameEngineSubsystem") CrateSystem(), &xferCRC, "Data\\INI\\Default\\Crate.ini", "Data\\INI\\Crate.ini");
		initSubsystem(ThePlayerList,"ThePlayerList", MSGNEW("GameEngineSubsystem") PlayerList(), NULL);
		initSubsystem(TheRecorder,"TheRecorder", createRecorder(), NULL);
		initSubsystem(TheRadar,"TheRadar", createRadar(), NULL);
		initSubsystem(TheVictoryConditions,"TheVictoryConditions", createVictoryConditions(), NULL);



	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheVictoryConditions = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		AsciiString fname;
		fname.format("Data\\%s\\CommandMap.ini", GetRegistryLanguage().str());
		initSubsystem(TheMetaMap,"TheMetaMap", MSGNEW("GameEngineSubsystem") MetaMap(), NULL, fname.str(), NULL);
		TheMetaMap->keepArrowsForCamera();

#if defined(_DEBUG) || defined(_INTERNAL)
		ini.load("Data\\INI\\CommandMapDebug.ini", INI_LOAD_MULTIFILE, NULL);
#endif

#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
		ini.load("Data\\INI\\CommandMapDemo.ini", INI_LOAD_MULTIFILE, NULL);
#endif

		// The player's own keys, which the launcher's Hotkeys page writes beside Options.ini:
		// CommandMap blocks laid over the ones above, and CommandButtonHotKey blocks for the command
		// bar.  Client only and never in the INI CRC, so a key here changes nothing for anyone else in
		// a match.  The file is the player's to edit by hand, and a broken one costs the keys from the
		// broken block on, not the start.  The options menu's Hotkeys page writes it too and reads it
		// again through HotKeyManager::reloadKeys.
		HotKeyManager::loadPlayerKeys();

		initSubsystem(TheActionManager,"TheActionManager", MSGNEW("GameEngineSubsystem") ActionManager(), NULL);
		//initSubsystem((CComObject<WebBrowser> *)TheWebBrowser,"(CComObject<WebBrowser> *)TheWebBrowser", (CComObject<WebBrowser> *)createWebBrowser(), NULL);
		initSubsystem(TheGameStateMap,"TheGameStateMap", MSGNEW("GameEngineSubsystem") GameStateMap, NULL, NULL, NULL );
		initSubsystem(TheGameState,"TheGameState", MSGNEW("GameEngineSubsystem") GameState, NULL, NULL, NULL );

		// Create the interface for sending game results
		// -online rates from OnlineSendReport, so its queue drops EA's results
		initSubsystem(TheGameResultsQueue,"TheGameResultsQueue",
			OnlineIsEnabled() ? OnlineCreateGameResults() : GameResultsInterface::createNewGameResultsInterface(), NULL, NULL, NULL, NULL);


	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheGameResultsQueue = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		// TheCommandStore parses these without the checksum, and the AI builds and hunts from them
		checksumFileContents( xferCRC, "Data\\INI\\Default\\CommandButton.ini" );
		checksumFactionFile( xferCRC, "Data\\INI\\CommandButton.ini" );
		checksumFactionFile( xferCRC, "Data\\INI\\CommandSet.ini" );
		checksumFileContents( xferCRC, "Data\\INI\\CommandSetReforged.ini" );
		// TheChallengeGenerals loads it without the checksum, and its StartsEnabled decides the Random
		// pool's candidates and whether a seat gets its starting buildings (GameLogic::startNewGame)
		checksumFactionFile( xferCRC, "Data\\INI\\ChallengeMode.ini" );
		// two seats of a mod's mission play the map its Campaign.ini names, and its scripts wait for the
		// mod's own sounds to end
		checksumModFiles( xferCRC, "Data\\INI\\Campaign.ini" );
		checksumModFiles( xferCRC, "Data\\INI\\SoundEffects.ini" );
		checksumModFiles( xferCRC, "Data\\INI\\Voice.ini" );
		checksumModFiles( xferCRC, "Data\\INI\\Speech.ini" );
		checksumModels( xferCRC );
		checksumModModels( xferCRC );

		xferCRC.close();
		TheWritableGlobalData->m_iniCRC = xferCRC.getCRC();
		DEBUG_LOG(("INI CRC is 0x%8.8X\n", TheGlobalData->m_iniCRC));

		TheSubsystemList->postProcessLoadAll();

		setFramesPerSecondLimit(TheGlobalData->m_framesPerSecondLimit);

		TheAudio->setOn(TheGlobalData->m_audioOn && TheGlobalData->m_musicOn, AudioAffect_Music);
		TheAudio->setOn(TheGlobalData->m_audioOn && TheGlobalData->m_soundsOn, AudioAffect_Sound);
		TheAudio->setOn(TheGlobalData->m_audioOn && TheGlobalData->m_sounds3DOn, AudioAffect_Sound3D);
		TheAudio->setOn(TheGlobalData->m_audioOn && TheGlobalData->m_speechOn, AudioAffect_Speech);
			
		// We're not in a network game yet, so set the network singleton to NULL.
		TheNetwork = NULL;

		//Create a default ini file for options if it doesn't already exist.
		//OptionPreferences prefs( TRUE );

		// If we turn m_quitting to FALSE here, then we throw away any requests to quit that
		// took place during loading. :-\ - jkmcd
		// If this really needs to take place, please make sure that pressing cancel on the audio 
		// load music dialog will still cause the game to quit.
		// m_quitting = FALSE;

		// for fingerprinting, we need to ensure the presence of these files


#if !defined(_INTERNAL) && !defined(_DEBUG)
		AsciiString dirName;
    dirName = TheArchiveFileSystem->getArchiveFilenameForFile("generalsbzh.sec");

    if (dirName.compareNoCase("genseczh.big") != 0)
		{
			DEBUG_LOG(("generalsbzh.sec was not found in genseczh.big - it was in '%s'\n", dirName.str()));
			m_quitting = TRUE;
		}
		
		dirName = TheArchiveFileSystem->getArchiveFilenameForFile("generalsazh.sec");
		const char *noPath = dirName.reverseFind('\\');
		if (noPath) {
			dirName = noPath + 1;
		}

		if (dirName.compareNoCase("musiczh.big") != 0)
		{
			DEBUG_LOG(("generalsazh.sec was not found in musiczh.big - it was in '%s'\n", dirName.str()));
			m_quitting = TRUE;
		}
#endif


		// initialize the MapCache
		TheMapCache = MSGNEW("GameEngineSubsystem") MapCache;
		TheMapCache->updateCache();


	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	sprintf(Buf,"----------------------------------------------------------------------------After TheMapCache->updateCache = %f seconds \n",((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		if (TheGlobalData->m_buildMapCache)
		{
			// just quit, since the map cache has already updated
			//populateMapListbox(NULL, true, true);
			m_quitting = TRUE;
		}
		
		// load the initial shell screen
		//TheShell->push( AsciiString("Menus/MainMenu.wnd") );
		
		// -campaign <campaign> <mission>: the menu's campaign start (setCampaignAndMission), then -file's path
		// with the mission's map, so its load screen, briefing and movies are the campaign's own
		if (TheGlobalData->m_initialCampaign.isNotEmpty() && TheCampaignManager)
		{
			AsciiString mission = TheGlobalData->m_initialMission;
			mission.toLower();	// the INI's names are kept lower case, and getMission compares as is
			TheCampaignManager->setCampaignAndMission( TheGlobalData->m_initialCampaign, mission );
			TheCampaignManager->setGameDifficulty( DIFFICULTY_NORMAL );
			if (TheCampaignManager->getCurrentMission())
				TheWritableGlobalData->m_initialFile = TheCampaignManager->getCurrentMap();
			// a challenge plays its general's army in slot 0, as the challenge menu sets it (setGeneralCampaign)
			const Campaign *campaign = TheCampaignManager->getCurrentCampaign();
			const GeneralPersona *persona = campaign && campaign->m_isChallengeCampaign && TheChallengeGenerals
				? TheChallengeGenerals->getPlayerGeneralByCampaignName( campaign->m_name ) : NULL;
			const Int templateNum = persona ? ThePlayerTemplateStore->getTemplateNumByName( persona->getPlayerTemplateName() ) : -1;
			if (templateNum >= 0)
			{
				TheChallengeGenerals->setCurrentPlayerTemplateNum( templateNum );
				// the challenge menu's setup of its game (ChallengeMenuInit), which no menu ran here
				if (TheChallengeGameInfo == NULL)
					TheChallengeGameInfo = NEW SkirmishGameInfo;
				TheChallengeGameInfo->init();
				TheChallengeGameInfo->clearSlotList();
				TheChallengeGameInfo->reset();
				TheChallengeGameInfo->enterGame();
				TheChallengeGameInfo->setMap( TheCampaignManager->getCurrentMap() );
				GameSlot slot;
				slot.setState( SLOT_PLAYER, ThePlayerTemplateStore->getNthPlayerTemplate( templateNum )->getDisplayName() );
				slot.setPlayerTemplate( templateNum );
				TheChallengeGameInfo->setSlot( 0, slot );
			}
			DEBUG_LOG(("-campaign: %s %s -> '%s'\n", TheGlobalData->m_initialCampaign.str(),
				TheGlobalData->m_initialMission.str(), TheGlobalData->m_initialFile.str()));
		}

		// This allows us to run a map/reply from the command line
		if (TheGlobalData->m_initialFile.isEmpty() == FALSE)
		{
			AsciiString fname = TheGlobalData->m_initialFile;
			fname.toLower();

			if (fname.endsWithNoCase(".map"))
			{
				TheWritableGlobalData->m_shellMapOn = FALSE;
				TheWritableGlobalData->m_playIntro = FALSE;
				thePendingMapFile = TheGlobalData->m_initialFile;
			}
			else if (fname.endsWithNoCase(".rep"))
			{
				/* Playback cannot start here.  init() ends with TheSubsystemList->resetAll(), and
					 RecorderClass::reset() closes the file it is playing back and drops the mode to
					 NONE - after which the queued MSG_NEW_GAME starts a replay game with no command
					 stream behind it and the recorder, seeing mode NONE, starts *recording* that empty
					 game over the replay it was asked to play.  The menu path is unaffected because by
					 then the reset is long past.  So remember the name and open it below.

					 The shell map goes off for the same reason the .map branch turns it off: it is a
					 live game of its own, and a replay that fails to open would otherwise leave the
					 process sitting in it, which from the outside looks exactly like a hung playback. */
				TheWritableGlobalData->m_shellMapOn = FALSE;
				TheWritableGlobalData->m_playIntro = FALSE;
				thePendingReplayFile = fname;
			}
			else if (fname.endsWithNoCase(".sav"))
			{
				TheWritableGlobalData->m_shellMapOn = FALSE;
				TheWritableGlobalData->m_playIntro = FALSE;
				thePendingSaveFile = TheGlobalData->m_initialFile;	// the name as given, not lowercased
			}
		}
		else if (TheGlobalData->m_netGameHosts.isNotEmpty())
		{
			/* Deferred for the same reason the replay is: the network game has to survive the
				 resetAll() that ends init(), and TheRecorder has to be past its reset before the
				 MSG_NEW_GAME that makes it start recording is queued. */
			TheWritableGlobalData->m_shellMapOn = FALSE;
			TheWritableGlobalData->m_playIntro = FALSE;
		}
		else if (TheGlobalData->m_autoSkirmishPlayers > 0)
		{
			startAutoSkirmish( TheGlobalData->m_autoSkirmishPlayers );
		}

		// 
		// the menus' map Options picked (MenuBackground): Zero Hour's, the base game's or a mod's
		{
			OptionPreferences pref;
			OptionPreferences::const_iterator picked = pref.find( "MenuBackground" );
			Shell_useMenuBackground( picked != pref.end() ? picked->second : AsciiString() );
			if (TheGlobalData->m_shellMapOn && Shell_menuMapHungBefore( pref ))
			{
				DEBUG_LOG(("The menus stay on their still picture: the graphics card gave up on their map before\n"));
				TheWritableGlobalData->m_shellMapOn = FALSE;
			}
		}
		if (TheMapCache && TheGlobalData->m_shellMapOn && TheMapCache->findMap( TheGlobalData->m_shellMapName ) == NULL)
		{
			// a picked map that does not load gives way to Zero Hour's before the menus go dark
			Shell_useMenuBackground( AsciiString() );
			if (TheMapCache->findMap( TheGlobalData->m_shellMapName ) == NULL)
				TheWritableGlobalData->m_shellMapOn = FALSE;
		}

		if(!TheGlobalData->m_playIntro)
			TheWritableGlobalData->m_afterIntro = TRUE;

		//initDisabledMasks();
		
	}
	catch (ErrorCode ec)
	{
		/* Every ErrorCode but ERROR_INVALID_D3D used to leave here without a word, and init then ran
			 on to its tail with half its subsystems missing - the first frame faulted on a NULL
			 TheGameLogic and the crash log blamed GameEngine::update() for a failure that happened
			 during startup.  Say which code it was and where it left the engine. */
		DEBUG_LOG(("GameEngine::init - ErrorCode %d escaped initialization (TheGameLogic=%p, TheGameClient=%p)\n",
			(Int)ec, TheGameLogic, TheGameClient));
		logRecentThrows();
		if (ec == ERROR_INVALID_D3D)
		{
			RELEASE_CRASHLOCALIZED("ERROR:D3DFailurePrompt", "ERROR:D3DFailureMessage");
		}
		if (ec == ERROR_OUT_OF_MEMORY)
		{
			ReleaseCrashOutOfMemory("GameEngine::init");
		}
		/* Anything else stops here as well.  Running on means running frames against subsystems that
			 were never built, and the access violation that follows names update() instead of the real
			 failure - which is how a bad -map argument came to read as "the game crashed on quit". */
		AsciiString why;
		why.format("GameEngine::init failed with ErrorCode 0x%08x.", (UnsignedInt)ec);
		RELEASE_CRASH((why.str()));
	}
	catch (const INIException &e)
	{
		if (e.mFailureMessage)
			RELEASE_CRASH((e.mFailureMessage));
		else
			RELEASE_CRASH(("Uncaught Exception during initialization."));
	}
	catch (decltype(INI_INVALID_DATA) code)
	{
		// an unnamed enum, so the ErrorCode catch above does not take it
		AsciiString why;
		why.format("GameEngine::init failed with INI error 0x%08x: game data (a mod's INI?) names something that is not there or cannot be used.", (UnsignedInt)code);
		RELEASE_CRASH((why.str()));

	}
	catch (...)
	{
		RELEASE_CRASH(("Uncaught Exception during initialization."));
	}

	// the main menu opens from under the table; Options > Skip Intro leaves out the doors, and EA's films with them
	const Bool skipsMovies = TheGlobalData->m_playIntro && ( TheGlobalData->m_skipIntro || !wantsIntroMovies() );
	const Bool opensOnMenu = skipsMovies && !TheGlobalData->m_headless && TheGlobalData->m_initialFile.isEmpty();
	if (skipsMovies)
	{
		TheWritableGlobalData->m_playIntro = FALSE;
		TheWritableGlobalData->m_playSizzle = FALSE;
	}

	if(!TheGlobalData->m_playIntro)
		TheWritableGlobalData->m_afterIntro = TRUE;

	initKindOfMasks();
	initDisabledMasks();
	initDamageTypeFlags();

	TheSubsystemList->resetAll();
	HideControlBar();

	startupHeapCheck( "after", AsciiString( "resetAll" ) );
	if (opensOnMenu)
		OpeningDoors_begin( TheGlobalData->m_skipIntro );
	else
		StartupProgress::stage = StartupProgress::UNWANTED;

#if defined(_WIN32)
	if ( !s_startupHeapBroken )
		DEBUG_LOG(( "HEAPCHECK: the process heap was whole at all %d checks of startup\n", s_startupHeapChecks ));
#endif

	/* Now that every subsystem has been reset, the recorder can be handed the replay and keep
		 it: the file stays open, the mode stays PLAYBACK, and the MSG_NEW_GAME appended here is
		 the one the logic acts on. */
	if (thePendingReplayFile.isNotEmpty())
	{
		if (!TheRecorder->playbackFile( thePendingReplayFile ))
		{
			DEBUG_LOG(("-replay: '%s' could not be played back\n", thePendingReplayFile.str()));
			// nobody is at the keyboard of a headless run: the main menu would be a process that never ends
			if (TheGlobalData->m_headless)
				TheGameEngine->setQuitting( TRUE );
			else
				TheWritableGlobalData->m_shellMapOn = TRUE;
		}
		thePendingReplayFile.clear();
	}

	/* Same point in the sequence, same reason: the world a save builds has to survive resetAll().
		 The menu path (doLoadGame in PopupSaveLoad.cpp) prepares a single player game first and falls
		 back to the shell if the load fails; do both here. */
	if (thePendingSaveFile.isNotEmpty())
	{
		startPendingSaveGame();
		thePendingSaveFile.clear();
	}

	if (thePendingMapFile.isNotEmpty())
	{
		TheWritableGlobalData->m_pendingFile = thePendingMapFile;
		GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
		msg->appendIntegerArgument( GAME_SINGLE_PLAYER );
		msg->appendIntegerArgument( DIFFICULTY_NORMAL );
		msg->appendIntegerArgument( 0 );
		InitRandom( 0 );
		thePendingMapFile.clear();
	}

	if (TheGlobalData->m_netGameHosts.isNotEmpty() && TheGlobalData->m_initialFile.isEmpty())
	{
		startAutoNetGame();
	}
}  // end init

/** -----------------------------------------------------------------------------------------------
	* Reset all necessary parts of the game engine to be ready to accept new game data 
	*/
static Bool theKeepNetworkThroughReset = FALSE;

void GameEngine_keepNetworkThroughReset( Bool keep )
{
	theKeepNetworkThroughReset = keep;
}

void GameEngine::reset( void )
{

	WindowLayout *background = TheWindowManager->winCreateLayout("Menus/BlankWindow.wnd");
	DEBUG_ASSERTCRASH(background,("We Couldn't Load Menus/BlankWindow.wnd"));
	// NULL when the file could not be read, which with the stock data means its drive has gone
	// (GameDataGone normally ends the game first); the backdrop is cosmetic, so go on without it
	if (background != NULL)
	{
		background->hide(FALSE);
		background->bringForward();
		background->getFirstWindow()->winClearStatus(WIN_STATUS_IMAGE);
	}
	Bool deleteNetwork = false;
	if (TheGameLogic->isInMultiplayerGame() && !theKeepNetworkThroughReset)
		deleteNetwork = true;

	// the clear-game tick resets from inside the tick; its sounds and effects have no game to play in
	LogicThread::discardEffects();
	TheSubsystemList->resetAll();
	// and what the objects' teardown asked for, GameLogic resetting last
	LogicThread::discardEffects();

	if (deleteNetwork)
	{
		DEBUG_ASSERTCRASH(TheNetwork, ("Deleting NULL TheNetwork!"));
		if (TheNetwork)
			delete TheNetwork;
		TheNetwork = NULL;
	}
	if(background)
	{
		background->destroyWindows();
		background->deleteInstance();
		background = NULL;
	}
}

/// -----------------------------------------------------------------------------------------------
DECLARE_PERF_TIMER(GameEngine_update)

/** -----------------------------------------------------------------------------------------------
 * Wall-clock pacing for the logic tick: update() may be called at any render rate, but a logic
 * frame is only "due" every 1000/logicFps milliseconds.
 *
 * A render pass longer than one logic frame owes the simulation more than one tick, and the debt
 * has to be payable or game speed silently becomes render speed - at 20fps a 30Hz match runs a
 * third slow. So the accumulator carries up to LOGIC_CATCHUP_MAX_FRAMES frames of debt and the
 * caller drains it in a loop, skipping the client half while it catches up.
 *
 * The cap is what keeps that from spiralling: when the logic frame itself is what blew the budget,
 * paying the debt would just queue more of the same work. Past the cap the surplus is dropped and
 * the match honestly runs slow - which is what the HUD's 'hz' readout reports.
 *
 * Free function (not a member, not static) so test_gameengine can link straight to it.
 */
Int GameEngine_logicCatchupMaxFrames( Int logicFps )
{
	if (logicFps <= 0)
		return 1;
	const Int frames = (Int)(logicFps * LOGIC_CATCHUP_MAX_MS / 1000.0f + 0.5f);
	return frames < 1 ? 1 : frames;
}

// ticks a wall second times percent over the native percent, rounded in integers, never under 1
static Int scaleFramesPerSecondBySpeed( Int fps, Int percent )
{
	const Int scaled = ( fps * percent + GAME_SPEED_PERCENT / 2 ) / GAME_SPEED_PERCENT;
	return scaled > 0 ? scaled : 1;
}

Int GameEngine_framesPerSecondForSpeed( Int percent )
{
	return scaleFramesPerSecondBySpeed( LOGICFRAMES_PER_SECOND, percent );
}

/* MSG_NEW_GAME refuses anything outside 1..1000 and falls back to m_framesPerSecondLimit
	 unclamped, so the answer stays inside that.  A FramesPerSecondLimit below retail's 15, or none at
	 all, is the native tick.  The game speed does not enter it: every speed ticks this often and the
	 speed scales the game time of a tick instead. */
Int GameEngine_matchFramesPerSecond( void )
{
	Int fps = TheGlobalData->m_framesPerSecondLimit;
	if (fps < ConvertRetailFramesWall( 15 ))
		fps = LOGICFRAMES_PER_SECOND;
	return fps > 1000 ? 1000 : fps;
}

Int GameEngine_roomFramesPerSecond( Int roomSpeedPercent )
{
	const Int fps = GameEngine_matchFramesPerSecond();
	if (!GameSpeed_isRoomSlow( roomSpeedPercent ))
		return fps;
	const Int slowed = ( fps * roomSpeedPercent + RETAIL_GAME_SPEED_PERCENT / 2 ) / RETAIL_GAME_SPEED_PERCENT;
	return slowed > 0 ? slowed : 1;
}

void GameEngine_appendNewGameRates( GameMessage *msg, Int gameSpeedPercent )
{
	DEBUG_ASSERTCRASH( msg->getArgumentCount() == 3, ("MSG_NEW_GAME's rates go after its mode, difficulty and rank points") );
	msg->appendIntegerArgument( GameEngine_roomFramesPerSecond( gameSpeedPercent ) );
	msg->appendIntegerArgument( ClampPlayerGameSpeedPercent( GameSpeed_ofRoomPick( gameSpeedPercent ) ) );
}

Int GameEngine_missionFramesPerSecond( Int askedRetailFps, Int matchFps )
{
	if (askedRetailFps <= 0 || askedRetailFps >= RETAIL_LOGICFRAMES_PER_SECOND)
		return matchFps;
	// game time: the cinematic keeps retail's pace against its wall-clock voices (23 asked is 15 ticks
	// at GAME_SPEED_PERCENT 150, a pace of 15 * 1.5 / 30 = 0.75 against retail's 23 / 30 = 0.77, the
	// nearest whole tick), the identity at 100
	return ConvertRetailFrames( askedRetailFps );
}

/* SET_FPS_LIMIT 30, or none, under a voiced cinematic would run its script waits and camera cuts at the
	 game speed while the speech keeps wall length (MD_CHI02's intro tail: 27.5 s for 34).  The signal is
	 the script's input hold rather than the letterbox: every stock intro disables input with it, the hold
	 is ScriptEngine state set on the tick (the letterbox is the display's, set after it, fades, and
	 -cinema raises it too), and Player.cpp and Drawable.cpp already read it as "a mission cinematic". */
Int GameEngine_cinematicFramesPerSecond( Int maxFps, Bool cinematic )
{
	// retail's pace from any game speed the mission was started at: 20 ticks at 150, 30 at 100
	const Int retailPace = GameEngine_framesPerSecondForSpeed( 100 );
	if (!cinematic || maxFps <= retailPace)
		return maxFps;
	return retailPace;
}

Bool GameEngine_isPacingCinematic( void )
{
	return TheGameLogic != NULL && TheGameLogic->isInSinglePlayerGame() && !TheGameLogic->isInReplayGame()
		&& TheNetwork == NULL && TheScriptEngine != NULL && TheScriptEngine->isInputHeldByScript();
}

// the rate the pacer runs at this pass
static Int pacedFramesPerSecond( Int maxFps )
{
	return GameEngine_cinematicFramesPerSecond( maxFps, GameEngine_isPacingCinematic() );
}

static Bool lastPassWasFast( void );	// below, beside s_passWasFast

/* A skirmish takes its game speed from the lobby and a replay plays at the ticks a second its match
	 recorded (or the speed keys' share of that), so their animations follow the pacer as a mission's do,
	 both ways.  A pass that ran a tick a pass (replay fast-forward, a seek, -turbo, -headless) has no
	 pacer and keeps the wall clock, 1, so a -turbo proof shot keeps its animation phase.  A network game
	 follows its room's rate the same way: the native tick, or fewer at a room's slow pick (0.5x is 15). */
Real GameEngine_missionTimeRate( void )
{
	if (TheGameLogic == NULL || lastPassWasFast()
			|| !( TheNetwork != NULL || TheGameLogic->isInSinglePlayerGame() || TheGameLogic->isInSkirmishGame() || TheGameLogic->isInReplayGame() ))
		return 1.0f;
	const Int fps = pacedFramesPerSecond( TheGameEngine->getFramesPerSecondLimit() );
	return fps > 0 ? (Real)fps / (Real)LOGICFRAMES_PER_SECOND : 1.0f;
}

Bool GameEngine_mayStartAnotherCatchupTick( Int ticksSoFar, Int maxTicks, Real elapsedMsInLoop )
{
	if (ticksSoFar >= maxTicks)
		return FALSE;
	return elapsedMsInLoop < LOGIC_CATCHUP_BUDGET_MS;
}

/* The debt survives on the accumulator and a pass under 16.7 ms earns less than a tick, so frames that
	 fit drain it on their own; only a pass over the line can build it, and that one is still paid. */
Bool GameEngine_catchupTickFitsPicture( Real passSoFarMS, Real lastTickMS )
{
	const Real PICTURE_MS = 16.7f;
	return passSoFarMS >= PICTURE_MS || passSoFarMS + lastTickMS * 1.25f < PICTURE_MS;
}

/* R1, smooth motion: when the last logic tick was due and how long a tick lasts, so the renderer can
	 show models between their last two logic states (W3DSmoothMotion.h).  Read, never written, by the
	 client; nothing here reaches the logic.  Set by noteLogicTickDue after each pass's ticks. */
static Int64 s_lastTickDueTicks = 0;
static Real s_msPerLogicTick = 0.0f;

Real GameEngine_tickFraction( Int64 now, Int64 due, Real msPerTick, Int64 ticksPerSecond )
{
	if (msPerTick <= 0.0f || ticksPerSecond <= 0)
		return 1.0f;
	const Real fraction = (Real)((double)(now - due) * 1000.0 / (double)ticksPerSecond) / msPerTick;
	return fraction < 0.0f ? 0.0f : (fraction > 1.0f ? 1.0f : fraction);
}

/* -recordfps: which of the logic frame's pictures the coming draw is.  The logic loop moves it on once a
	 pass and runs the next frame after the last one (the fast-mode branch in GameEngine::update). */
static Int s_videoPicture = 0;

static Bool isVideoFrame( Int frame )
{
	if (TheGlobalData->m_videoEndFrame <= 0 || TheGameLogic == NULL || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return FALSE;
	// -directorreplays records its replays' frames alone, back to back
	if (TheObserverCamera.isReplaying())
		return frame > 0 && TheObserverCamera.replayRecords( (UnsignedInt)frame );
	return frame >= TheGlobalData->m_videoStartFrame && frame <= TheGlobalData->m_videoEndFrame;
}

/* A pass that draws a recorded picture or runs the tick into the first one: one logic frame a pass
	 (fast mode in planLogicPass), and never a tick beside the draw (planOverlappedTick). */
static Bool isVideoPass( void )
{
	const Int frame = (Int)TheGameLogic->getFrame();
	return isVideoFrame( frame ) || isVideoFrame( frame + 1 );
}

/* -recordfps's pictures of a recorded logic frame.  A network game's clock is the network's, one logic
	 frame a pass or more, and -headless draws no picture to make more of */
static Int videoPicturesOn( Int frame )
{
	if (TheNetwork != NULL || TheGlobalData->m_headless || !isVideoFrame( frame ))
		return 1;
	return TheGlobalData->m_videoPictures;
}

Bool GameEngine_isVideoFrame( void )
{
	return TheGameLogic != NULL && isVideoFrame( (Int)TheGameLogic->getFrame() );
}

Int GameEngine_videoPictures( void )
{
	return TheGameLogic == NULL ? 1 : videoPicturesOn( (Int)TheGameLogic->getFrame() );
}

Bool GameEngine_videoBlends( void )
{
	if (TheGameLogic == NULL)
		return FALSE;
	const Int frame = (Int)TheGameLogic->getFrame();
	return videoPicturesOn( frame ) > 1 || videoPicturesOn( frame + 1 ) > 1;
}

Int GameEngine_videoFramesPerSecond( void )
{
	return TheNetwork != NULL || TheGlobalData->m_headless ? LOGICFRAMES_PER_SECOND
		: LOGICFRAMES_PER_SECOND * TheGlobalData->m_videoPictures;
}

Int GameEngine_videoPicture( void )
{
	// a match that ended between two pictures of a frame leaves the count where it was
	return GameEngine_videoPictures() > 1 ? s_videoPicture : 0;
}

Real GameEngine_pictureFrame( void )
{
	const Int pictures = GameEngine_videoPictures();
	return (Real)TheGameLogic->getFrame() - (Real)(pictures - 1 - GameEngine_videoPicture()) / (Real)pictures;
}

UnsignedInt GameEngine_pictureMilliseconds( void )
{
	const Int64 pictures = GameEngine_videoPictures();
	const Int64 shown = (Int64)TheGameLogic->getFrame() * pictures - (pictures - 1 - GameEngine_videoPicture());
	return shown <= 0 ? 0 : (UnsignedInt)(shown * 1000 / (LOGICFRAMES_PER_SECOND * pictures));
}

Real GameEngine_logicTickFraction( void )
{
	const Int pictures = GameEngine_videoPictures();
	if (pictures > 1)
		return (Real)(GameEngine_videoPicture() + 1) / (Real)pictures;
	return GameEngine_tickFraction( Clock_Ticks(), s_lastTickDueTicks, s_msPerLogicTick, Clock_Ticks_Per_Second() );
}

Bool GameEngine_isLogicFrameDue( Real& accumMs, Real elapsedMs, Int logicFps )
{
	if (logicFps <= 0)
		return TRUE;
	const Real msPerLogicFrame = 1000.0f / logicFps;
	const Real maxAccumMs = msPerLogicFrame * GameEngine_logicCatchupMaxFrames(logicFps);
	if (elapsedMs > maxAccumMs)
		elapsedMs = maxAccumMs;
	accumMs += elapsedMs;
	if (accumMs > maxAccumMs)
		accumMs = maxAccumMs;
	if (accumMs < msPerLogicFrame)
		return FALSE;
	accumMs -= msPerLogicFrame;
	return TRUE;
}

/** -----------------------------------------------------------------------------------------------
 * Update the game engine by updating the GameClient and GameLogic singletons.
 * The client runs as fast as possible; TheGameLogic is limited to a fixed wall-clock
 * framerate (m_maxFPS, the game-speed setting), so game speed does not scale with the
 * render framerate.
 */
#ifdef DEBUG_LOGGING
//
// Frame rate watchdog.  A slow logic frame and a slow render both show up to the player as the same
// stutter, and the logic-side slow-frame log cannot tell them apart because it never sees the client
// half of the loop.  So time both halves of every pass and, once a second, say what the rate was and
// where the time went - but only when the rate actually dropped, so a smooth match logs nothing.
//
extern Real TheClientDrawMS;			///< GameClient.cpp: how long the last TheDisplay->DRAW() took
extern Real TheSceneDrawMS;				///< ...of which the 3D world
extern Real TheUIDrawMS;					///< ...and the interface over it
extern Real TheUIPostDrawMS;			///< ...of which the overlays and the HUD strips
extern Real TheWindowRepaintMS;		///< ...and the window system's repaint
extern Real TheParticleUpdateMS;		///< GameClient.cpp: the three places particles cost
extern Real TheParticleFillMS;
extern Real TheTranslucentMS;
extern UnsignedInt TheTranslucentDraws;
extern UnsignedInt TheSortingPolygonsRefused;
extern UnsignedInt TheParticlesPastGroupLimit;
extern Real TheShadowMapMS;
extern Int TheShadowMapCasters;
extern UnsignedInt TheShadowMapDraws;
extern Real ThePostChainMS;
extern Real TheIconDrawMS;
extern UnsignedInt TheSceneDrawCalls;
extern Real TheSortingSortMS;
extern Real TheSortingCopyMS;
extern Real TheSortingDrawMS;
extern UnsignedInt TheSortingEntries;

/** Particle cost summed over an unattended run, per drawn frame, for HEADLESS PARTICLECOST. */
struct ParticleCostTotals
{
	Int			m_passes;
	double	m_updateMS;
	double	m_fillMS;
	double	m_flushMS;
	double	m_draws;
	double	m_particles;
	double	m_onScreen;
	double	m_refusedPolygons;
	double	m_pastGroupLimit;
	UnsignedInt	m_peakParticles;
};
static ParticleCostTotals theParticleCost;

#endif

// Outside the DEBUG_LOGGING block above on purpose: the frame-time histogram below is not debug
// instrumentation, it ships, and it needs this.
static Real engineElapsedMS( const Int64 &from, const Int64 &to )
{
	Int64 freq;
	freq = Clock_Ticks_Per_Second();
	if( freq < 1 )
		return 0.0f;
	return (Real)((double)(to - from) * 1000.0 / (double)freq);
}

/** -----------------------------------------------------------------------------------------------
 * Frame time as a distribution, not as an average.
 *
 * A mean is exactly the statistic that hides a stutter: a match that runs at 3ms and hitches to
 * 120ms four times a minute has a beautiful average and is horrible to play.  What a player feels
 * is the tail - so this keeps the tail and throws the mean in as an afterthought.
 *
 * A fixed histogram, because the alternative is keeping every sample: 0.25ms buckets out to 64ms
 * plus one overflow bucket, which is 257 Ints of static storage, no allocation, and one add per
 * frame.  Percentiles come out of the buckets (so they are accurate to a quarter of a millisecond,
 * which is far finer than anything that matters here); the worst frame is kept exactly, because the
 * worst frame is the one that gets complained about.
 */
class FrameTimeHistogram
{
public:
	enum { BUCKET_COUNT = 257, LAST_BUCKET = BUCKET_COUNT - 1 };
	static const Real BUCKET_MS;			// width of one bucket

	void reset( void )
	{
		m_count = 0;
		m_sumMS = 0.0;
		m_worstMS = 0.0f;
		m_worstAtFrame = 0;
		for( Int i = 0; i < BUCKET_COUNT; ++i )
			m_buckets[ i ] = 0;
	}

	void note( Real ms, UnsignedInt logicFrame )
	{
		if( ms < 0.0f )
			return;										// a clock that went backwards is not a frame time

		++m_count;
		m_sumMS += ms;
		if( ms > m_worstMS )
		{
			m_worstMS = ms;
			m_worstAtFrame = logicFrame;
		}

		Int bucket = (Int)(ms / BUCKET_MS);
		if( bucket > LAST_BUCKET )
			bucket = LAST_BUCKET;		// everything past 64ms lands together; it is all "terrible"
		++m_buckets[ bucket ];
	}

	Int count( void ) const { return m_count; }
	Real worstMS( void ) const { return m_worstMS; }
	UnsignedInt worstAtFrame( void ) const { return m_worstAtFrame; }
	Real meanMS( void ) const { return m_count ? (Real)(m_sumMS / m_count) : 0.0f; }
	double totalMS( void ) const { return m_sumMS; }

	/** The bucket boundary at or below which `fraction` of the frames fall.  Reported as the top of
		the bucket, so it never claims a frame was faster than it was. */
	Real percentileMS( Real fraction ) const
	{
		if( m_count <= 0 )
			return 0.0f;
		const Int target = (Int)(fraction * m_count);
		Int running = 0;
		for( Int i = 0; i < BUCKET_COUNT; ++i )
		{
			running += m_buckets[ i ];
			if( running > target )
				return (i == LAST_BUCKET) ? m_worstMS : (Real)(i + 1) * BUCKET_MS;
		}
		return m_worstMS;
	}

	/** How many frames took longer than `ms`.  This is the stutter count: pick the budget the
		frame is supposed to fit in and this says how often it did not. */
	Int countOver( Real ms ) const
	{
		Int over = 0;
		const Int firstBad = (Int)(ms / BUCKET_MS) + 1;
		for( Int i = firstBad; i < BUCKET_COUNT; ++i )
			over += m_buckets[ i ];
		return over;
	}

private:
	Int m_buckets[ BUCKET_COUNT ];
	Int m_count;
	double m_sumMS;
	Real m_worstMS;
	UnsignedInt m_worstAtFrame;
};

const Real FrameTimeHistogram::BUCKET_MS = 0.25f;

/* One for the whole loop pass - what the player's eye is on - and one for the logic tick alone,
	 because those are two different stutters with two different fixes: a long render frame drops a
	 picture, a logic tick over its 33ms budget drops the whole simulation behind the wall clock. */
static FrameTimeHistogram theFrameTimes;
static FrameTimeHistogram theLogicTimes;
static Bool theFrameTimesStarted = FALSE;

static FrameTimeHistogram theLowWindow;		///< the pictures since the 1% low was last read off
static Int theLowFramesPerSecond = 0;

Int GameEngine_lowFramesPerSecond( void )
{
	return theLowFramesPerSecond;
}

void GameEngine_noteLowPicture( Real ms, Bool inMatch )
{
	const double WINDOW_MS = 5000.0;
	const Real FASTER_SHARE = 0.99f;		// of the pictures, faster than the one the low is read off

	if( !inMatch )
	{
		theLowWindow.reset();
		theLowFramesPerSecond = 0;
		return;
	}
	theLowWindow.note( ms, 0 );
	if( theLowWindow.totalMS() < WINDOW_MS )
		return;
	theLowFramesPerSecond = REAL_TO_INT( 1000.0f / theLowWindow.percentileMS( FASTER_SHARE ) + 0.5f );
	theLowWindow.reset();
}

/* The pass split the way a logic thread would split it (docs/plans/LOGIC-THREAD.md, phase 0).
	 A pass that ran a tick and one that did not are two different frames, and the mixed tail hides
	 which of them is long.  Inside a pass, "render" is what a logic thread could run beside: the scene
	 render and present, W3DDisplay::draw from after the particle update to after End_Render.  "Sync"
	 is the rest of the pass minus the tick: input, the drawable walk, the view update, the particles,
	 audio, radar, UI.  "Overlapped" is what the pass would cost with the tick beside the render,
	 sync + max(render, tick), and for a pass without a tick the pass itself. */
Real TheOverlapWindowMS = 0.0f;			///< W3DDisplay::draw, after the particle update to after End_Render
static Real thePassLogicMS = 0.0f;
static Int thePassLogicTicks = 0;
static FrameTimeHistogram theTickPass, theTickSync, theTickRender, theTickLogic;
static FrameTimeHistogram theRenderPass, theRenderSync, theRenderRender, theOverlapped;
#ifdef DEBUG_LOGGING
/* The sun's depth pass a picture (W3DVolumetricShadowManager::renderShadowMap), for HEADLESS SHADOWMAP:
	 the scene timer holds it and cannot say how much of it, and a crowd's tail is in it. */
static FrameTimeHistogram theShadowPassTimes;
static double theShadowCasterSum = 0.0;
static double theShadowDrawSum = 0.0;
static Real theShadowNotedMS = 0.0f;			///< what this pass's earlier pictures noted, zeroed with the pass's counters
static Int theShadowNotedCasters = 0;
static UnsignedInt theShadowNotedDraws = 0;
#endif
static Int64 thePassStart = 0;			///< execute's pass start, moved on by every extra picture
static Int thePassPictures = 0;			///< the extra pictures this pass presented before its last

/* Phase 7.0's split of the sync point (GameEngine.h, ParkPart): this picture's parts, taken and zeroed
	 by GameEngine_noteFrameTime, and their sums over the pictures with a tick and those without. */
static Real theParkMS[ PARK_COUNT ];
static double theParkTickSum[ PARK_COUNT ];
static double theParkNoTickSum[ PARK_COUNT ];
static Int theSerialTicks = 0;
static double theSerialTickSum = 0.0, theSerialFlushSum = 0.0;

void GameEngine_noteParkMS( ParkPart part, Real ms )
{
	theParkMS[ part ] += ms;
}

void GameEngine_notePark( ParkPart part, Int64 start )
{
	const Int64 now = Clock_Ticks();
	theParkMS[ part ] += engineElapsedMS( start, now );
}

void GameEngine_noteFrameTime( Real ms, UnsignedInt logicFrame );

void GameEngine_noteExtraPicture( void )
{
	Int64 now;
	now = Clock_Ticks();
	// the pass's first picture is the one its tick ran beside; a later one ran beside the rest of it
	thePassLogicMS = 0.0f;
	thePassLogicTicks = thePassPictures == 0 ? 1 : 0;
	GameEngine_noteFrameTime( engineElapsedMS( thePassStart, now ), TheGameClient->getFrame() );
	++thePassPictures;
	thePassStart = now;
	TheOverlapWindowMS = 0.0f;
}

void GameEngine_noteFrameTime( Real ms, UnsignedInt logicFrame )
{
	/* The histogram deliberately ignores the opening second of a match, and the opening second of a
		 match is exactly where a player feels the game stutter.  So every long pass gets a line of its
		 own from the first frame onwards, whether or not the histogram has started.  Read it beside
		 SLOW LOGIC FRAME: a long pass with no logic line under it was spent on the client side. */
	const Real SLOW_PASS_MS = 25.0f;
	const Bool inMatch = TheGameLogic != NULL && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
	GameEngine_noteLowPicture( ms, inMatch && TheGameLogic->getFrame() > 0 );
	if( ms > SLOW_PASS_MS && inMatch )
	{
		/* A crowd over the bar every pass used to write and fflush a line 30 times
			 a second. Once a second is enough to see the pass is still slow. */
		static UnsignedInt s_lastSlowPassLogFrame = 0;
		static Int s_slowPassSkipped = 0;
		if( logicFrame < s_lastSlowPassLogFrame )
		{
			s_lastSlowPassLogFrame = 0;
			s_slowPassSkipped = 0;
		}
		if( logicFrame >= s_lastSlowPassLogFrame + LOGICFRAMES_PER_SECOND )
		{
			if( s_slowPassSkipped )
				DEBUG_LOG(("SLOW PASS frame %d: %.1f ms (%d more since last)\n", logicFrame, ms, s_slowPassSkipped));
			else
				DEBUG_LOG(("SLOW PASS frame %d: %.1f ms\n", logicFrame, ms));
			s_lastSlowPassLogFrame = logicFrame;
			s_slowPassSkipped = 0;
		}
		else
			++s_slowPassSkipped;
	}

	// this picture's sync point parts, its own whether or not anything counts them
	Real park[ PARK_COUNT ];
	for( Int i = 0; i < PARK_COUNT; ++i )
	{
		park[ i ] = theParkMS[ i ];
		theParkMS[ i ] = 0.0f;
	}

	if( !theFrameTimesStarted )
		return;
	theFrameTimes.note( ms, logicFrame );
	double *parkSum = thePassLogicTicks > 0 ? theParkTickSum : theParkNoTickSum;
	for( Int i = 0; i < PARK_COUNT; ++i )
		parkSum[ i ] += park[ i ];
#ifdef DEBUG_LOGGING
	// the sun's depth pass of this picture alone: an extra picture noted its share of the pass already
	theShadowPassTimes.note( TheShadowMapMS - theShadowNotedMS, logicFrame );
	theShadowCasterSum += TheShadowMapCasters - theShadowNotedCasters;
	theShadowDrawSum += TheShadowMapDraws - theShadowNotedDraws;
	theShadowNotedMS = TheShadowMapMS;
	theShadowNotedCasters = TheShadowMapCasters;
	theShadowNotedDraws = TheShadowMapDraws;
#endif

	const Real render = TheOverlapWindowMS;
	const Real sync = ms - thePassLogicMS - render;
	if( thePassLogicTicks > 0 )
	{
		theTickPass.note( ms, logicFrame );
		theTickSync.note( sync, logicFrame );
		theTickRender.note( render, logicFrame );
		theTickLogic.note( thePassLogicMS, logicFrame );
		theOverlapped.note( sync + ( render > thePassLogicMS ? render : thePassLogicMS ), logicFrame );
	}
	else
	{
		theRenderPass.note( ms, logicFrame );
		theRenderSync.note( sync, logicFrame );
		theRenderRender.note( render, logicFrame );
		theOverlapped.note( ms, logicFrame );
	}
}

/* The world's object count once a logic tick, debris and dying objects included, so a data change
	 that adds objects (more wreckage, more projectiles) is argued with a number.  Read-only, and only
	 in an unattended run that started counting. */
static UnsignedInt theObjectPeak = 0;
static UnsignedInt theObjectPeakFrame = 0;
static double theObjectSum = 0.0;
static Int theObjectTicks = 0;

void GameEngine_noteSerialTick( Real tickMS, Real flushMS )
{
	if( !theFrameTimesStarted )
		return;
	++theSerialTicks;
	theSerialTickSum += tickMS;
	theSerialFlushSum += flushMS;
}

void GameEngine_noteLogicTime( Real ms, UnsignedInt logicFrame )
{
	if( !theFrameTimesStarted )
		return;
	theLogicTimes.note( ms, logicFrame );

	const UnsignedInt objects = TheGameLogic ? TheGameLogic->getObjectCount() : 0;
	theObjectSum += objects;
	++theObjectTicks;
	if( objects > theObjectPeak )
	{
		theObjectPeak = objects;
		theObjectPeakFrame = logicFrame;
	}
}

/** Start counting.  Called when an unattended run actually begins, so the map load, the first
	 asset pass and the settling second are not counted as stutters - they are, but they are not the
	 kind anybody can do anything about, and leaving them in buries the ones that matter. */
static void startFrameTimeStats( void )
{
	theFrameTimes.reset();
	theLogicTimes.reset();
	theTickPass.reset(); theTickSync.reset(); theTickRender.reset(); theTickLogic.reset();
	theRenderPass.reset(); theRenderSync.reset(); theRenderRender.reset(); theOverlapped.reset();
	theObjectPeak = 0;
	theObjectPeakFrame = 0;
	theObjectSum = 0.0;
	theObjectTicks = 0;
	for( Int i = 0; i < PARK_COUNT; ++i )
		theParkTickSum[ i ] = theParkNoTickSum[ i ] = 0.0;
	theSerialTicks = 0;
	theSerialTickSum = theSerialFlushSum = 0.0;
	theFrameTimesStarted = TRUE;
#ifdef DEBUG_LOGGING
	memset( &theParticleCost, 0, sizeof(theParticleCost) );
	theShadowPassTimes.reset();
	theShadowCasterSum = theShadowDrawSum = 0.0;
#endif
}

static void reportFrameTimeStats( void )
{
	if( theFrameTimes.count() <= 0 )
		return;

	// The first two budgets are one logic tick and two, rounded to the tenth the line prints so the count
	// and the label agree (16.7 and 33.3 at 60 ticks a second, 33.3 and 66.7 at 30).  Over 25 ms is a
	// picture that missed a refresh on a vsynced 60 Hz screen, where every frame is a multiple of 16.7;
	// that one is the screen's and stays whatever the logic's rate.
	const Real tickBudgetMS = (Real)(Int)( MSEC_PER_LOGICFRAME_REAL * 10.0f + 0.5f ) / 10.0f;
	const Real twoTickBudgetMS = (Real)(Int)( 2.0f * MSEC_PER_LOGICFRAME_REAL * 10.0f + 0.5f ) / 10.0f;
	const Real overTick = 100.0f * theFrameTimes.countOver( tickBudgetMS ) / theFrameTimes.count();
	const Real overTwoTicks = 100.0f * theFrameTimes.countOver( twoTickBudgetMS ) / theFrameTimes.count();
	DEBUG_LOG(("HEADLESS FRAMETIME: %d frames | mean %.2f p50 %.2f p95 %.2f p99 %.2f p99.9 %.2f worst %.2f ms (frame %d) | over %.1fms %d (%.2f%%) | over %.1fms %d (%.2f%%) | over 25.0ms %d\n",
						 theFrameTimes.count(), theFrameTimes.meanMS(),
						 theFrameTimes.percentileMS( 0.50f ), theFrameTimes.percentileMS( 0.95f ),
						 theFrameTimes.percentileMS( 0.99f ), theFrameTimes.percentileMS( 0.999f ),
						 theFrameTimes.worstMS(), theFrameTimes.worstAtFrame(),
						 tickBudgetMS, theFrameTimes.countOver( tickBudgetMS ), overTick,
						 twoTickBudgetMS, theFrameTimes.countOver( twoTickBudgetMS ), overTwoTicks,
						 theFrameTimes.countOver( 25.0f )));
	// the same passes split for the logic thread plan: mean/p50/p99/p99.9 of each part
	#define PASS_SPLIT(h) (h).meanMS(), (h).percentileMS( 0.50f ), (h).percentileMS( 0.99f ), (h).percentileMS( 0.999f )
	DEBUG_LOG(("HEADLESS PASSES TICK: %d | pass %.2f/%.2f/%.2f/%.2f | sync %.2f/%.2f/%.2f/%.2f | render %.2f/%.2f/%.2f/%.2f | logic %.2f/%.2f/%.2f/%.2f ms mean/p50/p99/p99.9\n",
						 theTickPass.count(), PASS_SPLIT( theTickPass ), PASS_SPLIT( theTickSync ),
						 PASS_SPLIT( theTickRender ), PASS_SPLIT( theTickLogic )));
	DEBUG_LOG(("HEADLESS PASSES NOTICK: %d | pass %.2f/%.2f/%.2f/%.2f | sync %.2f/%.2f/%.2f/%.2f | render %.2f/%.2f/%.2f/%.2f ms mean/p50/p99/p99.9\n",
						 theRenderPass.count(), PASS_SPLIT( theRenderPass ), PASS_SPLIT( theRenderSync ),
						 PASS_SPLIT( theRenderRender )));
	DEBUG_LOG(("HEADLESS PASSES OVERLAPPED: %d | %.2f/%.2f/%.2f/%.2f ms mean/p50/p99/p99.9, every pass with the tick beside the render\n",
						 theOverlapped.count(), PASS_SPLIT( theOverlapped )));
	#undef PASS_SPLIT
	// phase 7.0: the sync above, part by part, means over the same pictures; "other" is what no part names
	for( Int withTick = 1; withTick >= 0; --withTick )
	{
		const FrameTimeHistogram &sync = withTick ? theTickSync : theRenderSync;
		const double *sum = withTick ? theParkTickSum : theParkNoTickSum;
		if( sync.count() <= 0 )
			continue;
		Real part[ PARK_COUNT ];
		Real named = 0.0f;
		for( Int i = 0; i < PARK_COUNT; ++i )
		{
			part[ i ] = (Real)( sum[ i ] / sync.count() );
			named += part[ i ];
		}
		DEBUG_LOG(("HEADLESS PARK %s: %d | radar %.2f audio %.2f input %.2f gui %.2f drawables %.2f drawreads %.2f display %.2f messages %.2f view %.2f particles %.2f reads %.2f flush %.2f ui %.2f other %.2f | sync %.2f ms mean\n",
							 withTick ? "TICK" : "NOTICK", sync.count(),
							 part[ PARK_RADAR ], part[ PARK_AUDIO ], part[ PARK_INPUT ], part[ PARK_GUI ],
							 part[ PARK_DRAWABLES ], part[ PARK_DRAWREADS ], part[ PARK_DISPLAY ], part[ PARK_MESSAGES ],
							 part[ PARK_VIEW ], part[ PARK_PARTICLES ], part[ PARK_READS ], part[ PARK_FLUSH ], part[ PARK_UI ],
							 sync.meanMS() - named, sync.meanMS()));
	}
	if( theSerialTicks > 0 )
		DEBUG_LOG(("HEADLESS SERIAL TICKS: %d | tick %.2f flush %.2f ms mean, the tick as the logic thread timed it and the flush after it, both in the pass's logic time\n",
							 theSerialTicks, (Real)( theSerialTickSum / theSerialTicks ), (Real)( theSerialFlushSum / theSerialTicks )));
	if (TheGlobalData)
	{
		const char *lodName = "off";
		if (TheGameLODManager && TheGlobalData->isDynamicLODEnabled())
		{
			const DynamicGameLODLevel lod = TheGameLODManager->getDynamicLODLevel();
			if (lod >= DYNAMIC_GAME_LOD_LOW && lod < DYNAMIC_GAME_LOD_COUNT)
				lodName = TheGameLODManager->getDynamicGameLODLevelName(lod);
		}
		DEBUG_LOG(("QUALITY: filter %d aniso %d particles %d (in force %d) msaaLevel %d vsync %d shadows vol %d decal %d trees %d heat %d dynamicLOD %s\n",
							 TheGlobalData->m_textureFilterMode,
							 TheGlobalData->m_anisotropyLevel,
							 TheGlobalData->m_maxParticleCount,
							 TheGlobalData->getEffectiveParticleCap(),
							 TheGlobalData->m_msaaLevel,
							 (Int)TheGlobalData->m_vsync,
							 (Int)TheGlobalData->m_useShadowVolumes,
							 (Int)TheGlobalData->m_useShadowDecals,
							 (Int)TheGlobalData->m_useTrees,
							 (Int)TheGlobalData->m_useHeatEffects,
							 lodName));
	}

#ifdef DEBUG_LOGGING
	if( theShadowPassTimes.count() > 0 )
	{
		DEBUG_LOG(("HEADLESS SHADOWMAP: %d pictures | mean %.2f p50 %.2f p95 %.2f p99 %.2f worst %.2f ms (frame %d) | %.0f casters, %.0f draws a picture\n",
							 theShadowPassTimes.count(), theShadowPassTimes.meanMS(),
							 theShadowPassTimes.percentileMS( 0.50f ), theShadowPassTimes.percentileMS( 0.95f ),
							 theShadowPassTimes.percentileMS( 0.99f ), theShadowPassTimes.worstMS(),
							 theShadowPassTimes.worstAtFrame(),
							 theShadowCasterSum / theShadowPassTimes.count(),
							 theShadowDrawSum / theShadowPassTimes.count()));
	}
	if( theParticleCost.m_passes > 0 )
	{
		const double passes = (double)theParticleCost.m_passes;
		DEBUG_LOG(("HEADLESS PARTICLECOST: per drawn frame | update %.3f fill %.3f translucent flush %.3f ms | %.1f translucent draws | %.0f particles, %.0f on screen, peak %u | not drawn: %.0f polygons refused by the sorting pool, %.0f particles past the per-system limit\n",
							 theParticleCost.m_updateMS / passes, theParticleCost.m_fillMS / passes,
							 theParticleCost.m_flushMS / passes, theParticleCost.m_draws / passes,
							 theParticleCost.m_particles / passes, theParticleCost.m_onScreen / passes,
							 theParticleCost.m_peakParticles,
							 theParticleCost.m_refusedPolygons / passes, theParticleCost.m_pastGroupLimit / passes));
	}
#endif

	if( theLogicTimes.count() > 0 )
	{
		// a tick that took two ticks' time, which no catch-up hides (33.3 at 60 ticks a second, 66.7 at 30)
		const Real twoTickBudgetMS = (Real)(Int)( 2.0f * MSEC_PER_LOGICFRAME_REAL * 10.0f + 0.5f ) / 10.0f;
		DEBUG_LOG(("HEADLESS LOGICTIME: %d ticks | mean %.2f p50 %.2f p95 %.2f p99 %.2f p99.9 %.2f worst %.2f ms (frame %d) | over %.1fms %d\n",
							 theLogicTimes.count(), theLogicTimes.meanMS(),
							 theLogicTimes.percentileMS( 0.50f ), theLogicTimes.percentileMS( 0.95f ),
							 theLogicTimes.percentileMS( 0.99f ), theLogicTimes.percentileMS( 0.999f ),
							 theLogicTimes.worstMS(), theLogicTimes.worstAtFrame(),
							 twoTickBudgetMS, theLogicTimes.countOver( twoTickBudgetMS )));
	}

	if( theObjectTicks > 0 )
	{
		DEBUG_LOG(("HEADLESS OBJECTS: peak %u (frame %u) | mean %.0f over %d ticks\n",
							 theObjectPeak, theObjectPeakFrame, theObjectSum / theObjectTicks, theObjectTicks));
	}
}

/** -----------------------------------------------------------------------------------------------
 * -autocamera <n>: every n seconds, put the camera where the fighting is.
 *
 * A soak run watches from a free camera that never moves, and everything a moving camera drags in
 * behind it - the terrain window scrolling, the shroud, models and textures loading the first time
 * they come on screen - is invisible to a run that stares at one spot.  That is exactly the blind
 * spot a stutter likes to live in, so the measurement has to move the camera itself.
 *
 * "Where the fighting is" is decided the cheapest way that actually works: a coarse grid over the
 * map, one tally pass over every playable player's units, and the cell holding units from the most
 * sides wins.  A cell with two armies in it beats a cell with a bigger single army, which is the
 * difference between watching a battle and watching a base.  One walk of the object lists every n
 * seconds costs nothing next to the logic frame it rides on.
 */
enum { AUTOCAM_GRID = 16 };
static Int s_autoCamUnits[ AUTOCAM_GRID * AUTOCAM_GRID ];
static PlayerMaskType s_autoCamSides[ AUTOCAM_GRID * AUTOCAM_GRID ];

struct AutoCamTally
{
	PlayerMaskType sideBit;
	Real originX, originY, spanX, spanY;
};

static void autoCameraTallyObject( Object *obj, void *userData )
{
	AutoCamTally *t = (AutoCamTally *)userData;
	if( obj == NULL )
		return;
	// Units, not buildings: a base sits still and is not what anyone would look at.
	if( !obj->isKindOf( KINDOF_INFANTRY ) && !obj->isKindOf( KINDOF_VEHICLE ) &&
			!obj->isKindOf( KINDOF_AIRCRAFT ) )
		return;

	const Coord3D *pos = obj->getPosition();
	Int cx = (Int)(( pos->x - t->originX ) / t->spanX * AUTOCAM_GRID);
	Int cy = (Int)(( pos->y - t->originY ) / t->spanY * AUTOCAM_GRID);
	if( cx < 0 ) cx = 0;
	if( cy < 0 ) cy = 0;
	if( cx >= AUTOCAM_GRID ) cx = AUTOCAM_GRID - 1;
	if( cy >= AUTOCAM_GRID ) cy = AUTOCAM_GRID - 1;

	const Int cell = cy * AUTOCAM_GRID + cx;
	++s_autoCamUnits[ cell ];
	s_autoCamSides[ cell ] |= t->sideBit;
}

static Int autoCameraCountBits( PlayerMaskType v )
{
	Int n = 0;
	while( v ) { n += (v & 1); v >>= 1; }
	return n;
}

/** -----------------------------------------------------------------------------------------------
 * -camera <x> <y>: point the camera at one map position, once, when the match starts.
 *
 * Applied on the first in-game frame rather than at parse time: TheTacticalView does not exist yet
 * while the command line is read, and the map's own starting view is set during load and would win.
 */
static void updateFixedCamera( void )
{
	if( !TheGlobalData->m_cameraLookSet || TheTacticalView == NULL || TheTerrainLogic == NULL )
		return;
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() )
		return;

	Coord3D look;
	look.x = TheGlobalData->m_cameraLook.x;
	look.y = TheGlobalData->m_cameraLook.y;
	look.z = TheTerrainLogic->getGroundHeight( look.x, look.y );
	TheTacticalView->lookAt( &look );

	// held every frame, not set once: the map's own starting view and the shell's reset both land
	// after the first in-game frame and put the camera back on the player's base.
	static Bool logged = FALSE;
	if( !logged )
	{
		logged = TRUE;
		DEBUG_LOG(("CAMERA: holding (%.0f,%.0f)\n", look.x, look.y));
	}
}

/** -----------------------------------------------------------------------------------------------
 * -uidrill <n>: minimise the command bar, put it back, and re-apply its scheme, over and over.
 *
 * The bar drifted up the screen a few pixels at a time and only under a sequence no unattended run
 * performs: a panel that is away when its layout is rebuilt.  Nothing the AI does touches the bar,
 * -scenario gives orders and never opens a menu, and the drift is small enough per rebuild that
 * one cycle by hand looks like nothing.  So the drill does the two halves on alternate ticks - a
 * toggle, then a rebuild once the slide has arrived - and writes where the bar landed each time.
 * A run that holds one pair of numbers for its whole life is a bar that stays put; a run whose
 * numbers walk is the bug.
 */
static void updateUIDrill( void )
{
	if( TheGlobalData->m_uiDrill <= 0 || TheControlBar == NULL || TheGameLogic == NULL )
		return;
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() )
		return;

	// once per logic frame, not once per render frame: the renderer is uncapped and would run the
	// whole cycle several times over on the one frame it is due
	static UnsignedInt lastTickFrame = 0xffffffff;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if( frame < (UnsignedInt)TheGlobalData->m_uiDrill || frame == lastTickFrame )
		return;
	if( ( frame % (UnsignedInt)TheGlobalData->m_uiDrill ) != 0 )
		return;
	lastTickFrame = frame;

	static Int tick = 0;
	const Bool toggling = ( ( tick++ & 1 ) == 0 );

	if( toggling )
	{
		TheControlBar->toggleControlBarStage();
	}
	else if( ThePlayerList )
	{
		// what setControlBarSchemeByPlayer reaches: ControlBarScheme::init, which calls layoutPanels
		TheControlBar->setControlBarSchemeByPlayer( ThePlayerList->getLocalPlayer() );
	}

	ControlBar_logPlacement( toggling ? "toggle" : "relayout", (Int)frame );
}

/** -----------------------------------------------------------------------------------------------
 * -resdrill <frame> [w] [h]: change the resolution from inside a running match.
 *
 * The options menu is the only way a player reaches this, and a script cannot open a menu.  What
 * happens after the device resets - the shell thrown away and rebuilt, the command bar built again
 * while the match that owns it is still running - is where it crashed, and the whole sequence lives
 * in OptionsMenu.cpp so that this drill runs the real one rather than a copy of it.
 */
/* The rebuild frees the CommandButton table and builds a new one.  Nothing dereferences the old
	 entries unless the bar is showing a command set, and the bar shows one only while something is
	 selected - so a drill that selects nothing walks straight past the defect this is here to catch.
	 Pick a structure: its command set is the one with production buttons on it. */
static void resDrillSelectObject( Object *obj, void *userData )
{
	Drawable **found = (Drawable **)userData;
	if( *found != NULL || obj == NULL || !obj->isKindOf( KINDOF_STRUCTURE ) )
		return;
	*found = obj->getDrawable();
}

static void updateResDrill( void )
{
	if( TheGlobalData->m_resDrillFrame <= 0 || TheGameLogic == NULL )
		return;
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() )
		return;
	if( TheGameLogic->getFrame() < (UnsignedInt)TheGlobalData->m_resDrillFrame )
		return;

	/* Two stages, two seconds apart.  The first presses Accept, which leaves the "keep this
		 resolution?" box on screen; the second answers it with Cancel, which is DeclineResolution -
		 the mode goes back and the shell and the command bar are built a second time, from inside the
		 box's own handler, over what the first rebuild left.  Answering in the same breath as Accept
		 would be a sequence no player can perform.

		 The wait is on the wall clock and not on logic frames because stage one opens the quit menu,
		 the way a player reaches the options screen in a match, and that menu pauses the game.  A
		 paused single-player game runs no logic at all, so a frame count here would never come due. */
	const UnsignedInt RES_DRILL_DISMISS_DELAY_MS = 2000;

	static Bool applied = FALSE;
	static Bool dismissed = FALSE;
	static UnsignedInt appliedTimeMs = 0;

	if( applied )
	{
		if( dismissed || Clock_Milliseconds() - appliedTimeMs < RES_DRILL_DISMISS_DELAY_MS )
			return;
		dismissed = TRUE;
		ResolutionDrillDismiss( TheGlobalData->m_resDrillKeep );
		return;
	}
	applied = TRUE;
	appliedTimeMs = Clock_Milliseconds();

	if( TheGlobalData->m_headless )
	{
		// a headless run has a 100x100 device it never draws to; resetting it proves nothing
		DEBUG_LOG(("RESDRILL: refused, this run is headless\n"));
		dismissed = TRUE;
		return;
	}

	Drawable *pick = NULL;
	if( ThePlayerList && TheInGameUI )
	{
		Player *local = ThePlayerList->getLocalPlayer();
		if( local )
			local->iterateObjects( resDrillSelectObject, &pick );
		if( pick )
		{
			TheInGameUI->deselectAllDrawables();
			TheInGameUI->selectDrawable( pick );
			DEBUG_LOG(("RESDRILL: selected drawable %d so the bar is showing a command set\n",
				(Int)pick->getID()));
		}
		else
		{
			DEBUG_LOG(("RESDRILL: nothing to select, the bar will be empty\n"));
		}
	}

	ResolutionDrillApply( TheGlobalData->m_resDrillX, TheGlobalData->m_resDrillY );
}

/** -----------------------------------------------------------------------------------------------
 * The two switches that decide whether the game answers the player at all.
 *
 * A paused match runs no logic: production stops, units stand still, the camera keys do nothing.
 * A disabled UI is the other half - WindowXlat hands every mouse and key message to the window
 * system first and only then marks it used, so the menus go on answering clicks while nothing in
 * the game moves.  Together they are the state a player describes as "the interface works but the
 * game does not", and neither of them shows up in any other line of the log.
 *
 * Written down whenever either one moves, because the player who meets this is not the person who
 * can reproduce it on demand with a switch turned on.
 */
static void updateInputWatch( void )
{
	static Int lastInputEnabled = -1;
	static Int lastPaused = -1;

	if( TheInGameUI == NULL || TheGameLogic == NULL )
		return;

	static Int lastShellActive = -1;

	const Int inputEnabled = TheInGameUI->getInputEnabled() ? 1 : 0;
	const Int paused = TheGameLogic->isGamePaused() ? 1 : 0;
	const Int shellActive = ( TheShell != NULL && TheShell->isShellActive() ) ? 1 : 0;

	if( inputEnabled == lastInputEnabled && paused == lastPaused && shellActive == lastShellActive )
		return;

	lastInputEnabled = inputEnabled;
	lastPaused = paused;
	lastShellActive = shellActive;

	DEBUG_LOG(("INPUTWATCH: frame %d, input enabled %d, game paused %d, shell active %d, quit menu %d, in game %d\n",
		TheGameLogic->getFrame(), inputEnabled, paused, shellActive,
		TheInGameUI->isQuitMenuVisible() ? 1 : 0,
		( TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() ) ? 1 : 0));
}

static void updateAutoCamera( void )
{
	if( TheGlobalData->m_autoCameraSeconds <= 0 || TheTacticalView == NULL || TheTerrainLogic == NULL )
		return;
	if( !TheGameLogic->isInGame() || TheGameLogic->isInShellGame() )
		return;

	/* This runs once per *render* frame, and the renderer is uncapped - so a plain modulo of the
		 logic frame fires ten times over on the one frame it is due, each time walking every object
		 list in the game.  Remember the frame it last acted on instead. */
	static UnsignedInt lastMoveFrame = 0xffffffff;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const UnsignedInt period = (UnsignedInt)TheGlobalData->m_autoCameraSeconds * LOGICFRAMES_PER_SECOND;
	if( frame == lastMoveFrame || (frame % period) != 0 )
		return;
	lastMoveFrame = frame;

	Region3D extent;
	TheTerrainLogic->getExtent( &extent );
	AutoCamTally tally;
	tally.originX = extent.lo.x;
	tally.originY = extent.lo.y;
	tally.spanX = extent.width();
	tally.spanY = extent.height();
	if( tally.spanX <= 1.0f || tally.spanY <= 1.0f )
		return;						// no map to speak of

	for( Int i = 0; i < AUTOCAM_GRID * AUTOCAM_GRID; ++i )
	{
		s_autoCamUnits[ i ] = 0;
		s_autoCamSides[ i ] = 0;
	}

	for( Int p = 0; p < ThePlayerList->getPlayerCount() && p < MAX_PLAYER_COUNT; ++p )
	{
		Player *player = ThePlayerList->getNthPlayer( p );
		if( !player->isPlayableSide() || player->isPlayerObserver() )
			continue;
		tally.sideBit = player->getPlayerMask();
		player->iterateObjects( autoCameraTallyObject, &tally );
	}

	/* Contested first, crowded second.  Squaring the number of sides present is enough to make any
		 two-sided cell outrank any one-sided one at realistic army sizes, without a special case. */
	Int bestCell = -1;
	Int bestScore = 0;
	for( Int c = 0; c < AUTOCAM_GRID * AUTOCAM_GRID; ++c )
	{
		if( s_autoCamUnits[ c ] == 0 )
			continue;
		const Int sides = autoCameraCountBits( s_autoCamSides[ c ] );
		const Int score = s_autoCamUnits[ c ] * sides * sides;
		if( score > bestScore )
		{
			bestScore = score;
			bestCell = c;
		}
	}
	if( bestCell < 0 )
		return;						// nobody has a unit anywhere; leave the camera alone

	Coord3D look;
	look.x = tally.originX + ( (bestCell % AUTOCAM_GRID) + 0.5f ) * tally.spanX / AUTOCAM_GRID;
	look.y = tally.originY + ( (bestCell / AUTOCAM_GRID) + 0.5f ) * tally.spanY / AUTOCAM_GRID;
	look.z = TheTerrainLogic->getGroundHeight( look.x, look.y );
	TheTacticalView->lookAt( &look );

	DEBUG_LOG(("AUTOCAMERA: frame %d -> (%.0f,%.0f), %d units from %d sides\n",
						 frame, look.x, look.y,
						 s_autoCamUnits[ bestCell ], autoCameraCountBits( s_autoCamSides[ bestCell ] )));
}

/** -----------------------------------------------------------------------------------------------
 * Why an unattended run is over, or NULL while it is still going.  The string is what the log line
 * says, so the reason and the report of it cannot drift apart.
 *
 * VictoryConditions publishes the end frame for a free-camera observer too, so nothing here
 * re-derives who won.  It has one trap: 'not decided yet' and 'decided on frame 0' are the same
 * stored zero, and the check starts running before a map has finished placing its objects - at
 * which point every player owns nothing and therefore looks eliminated.  Requiring the end frame to
 * be past the first second is what keeps an unpopulated map from reading as an instant draw.
 */
const char *GameEngine_headlessRunResult( UnsignedInt frame, UnsignedInt victoryEndFrame, Int maxGameFrames )
{
	const UnsignedInt SETTLE_FRAMES = LOGICFRAMES_PER_SECOND;
	if (victoryEndFrame > SETTLE_FRAMES)
		return "decided";
	if (maxGameFrames > 0 && frame >= (UnsignedInt)maxGameFrames)
		return "frame limit reached";
	return NULL;
}

extern void AIUpdate_resetMoveTrace( void );	///< -tracemove: forget the unit the last match followed

/** -----------------------------------------------------------------------------------------------
 * -maxframes' own frame.  One engine pass can run several logic frames to catch up with the clock, and
 * the end of an unattended run is only looked at after the pass, so under load a run could end a frame
 * or two past its limit: two copies of a network game stopped on 1801 and 1802 and were compared
 * there, which can only disagree.  So the catch-up stops on the limit's frame, and that frame's CRC is
 * logged the moment the logic finishes it ("HEADLESS CRC AT LIMIT"), whatever happens after.
 *
 * ZH_TEST_FRAME_LIMIT_OVERSHOOT=<n>, a test's switch and never a player's: the run goes on n frames
 * past the limit, so a harness can show that it compares at the limit however far a run went.
 */
static Int frameLimitOvershoot( void )
{
	static Int overshoot = -1;
	if (overshoot < 0)
	{
		const char *value = getenv( "ZH_TEST_FRAME_LIMIT_OVERSHOOT" );
		overshoot = value != NULL ? atoi( value ) : 0;
		if (overshoot < 0)
			overshoot = 0;
	}
	return overshoot;
}

/// TRUE once the logic has finished -maxframes' frame; on that frame itself, its CRC goes to the log
static Bool noteFrameLimit( void )
{
	static Bool logged = FALSE;
	const Int limit = TheGlobalData->m_maxGameFrames;
	if (limit <= 0 || TheGameLogic->getFrame() < (UnsignedInt)limit)
		return FALSE;
	if (!logged && TheGameLogic->getFrame() == (UnsignedInt)limit)
	{
		logged = TRUE;
		DEBUG_LOG(("HEADLESS CRC AT LIMIT: 0x%08X at frame %d\n", TheGameLogic->getCRC( CRC_RECALC ), limit));
	}
	return TRUE;
}

/** -----------------------------------------------------------------------------------------------
 * -headless: decide whether the unattended run is finished, and if it is, write down how it went
 * and quit.  Two ways to finish: the match is decided, or -maxframes ran out.
 */
/** -----------------------------------------------------------------------------------------------
 * -screenshot <n> when there is no match to count frames of: photograph a menu.
 *
 * The unattended block below counts logic frames, and a run sitting in the shell has none - the
 * logic frame counter stays where the last game left it, which for -skirmishlobby is zero, so the
 * request never fires and a layout change to a menu could not be looked at from a script.  Here n
 * counts engine passes instead, which is a duration rather than a frame number: at a vsynced 60Hz
 * 200 is about three seconds, long enough for the shell to build the screen.
 *
 * -autoskirmish runs pass through the shell on their way into the match, so this stands down for
 * them: their n means the frame of the match, not the wait for it.
 *
 * Counting starts when the shell has a screen on its stack.  The passes before that are the intro
 * and the first load, which took 1500 of them here, and a picture taken during them is of nothing.
 */
static void updateShellScreenShot( void )
{
	if (TheGlobalData->m_screenShotFrame <= 0 || TheGlobalData->m_headless ||
			TheGlobalData->m_autoSkirmishPlayers > 0 || TheDisplay == NULL)
		return;
	if (TheGameLogic != NULL && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame())
		return;
	if (TheShell == NULL || TheShell->getScreenCount() <= 0)
		return;

	static UnsignedInt shellPasses = 0;
	static Bool shotTaken = FALSE;
	if (shotTaken)
		return;

	if (++shellPasses >= (UnsignedInt)TheGlobalData->m_screenShotFrame)
	{
		shotTaken = TRUE;
		TheDisplay->takeScreenShot();
		DEBUG_LOG(("-screenshot: asked for one of the shell after %d passes\n", shellPasses));
	}
}

/* What every army of an unattended run was made of, whoever made it: factory, special power or script.
 * The score keeper's own list leaves out what scores nothing, and a mod's stray object (a cinematic
 * extra, a dummy) is exactly that. */
struct ArmyEntry
{
	std::set< ObjectID > seen;		///< every one of the template ever seen alive
	AsciiString madeBy;						///< what made the first one, "-" when nothing alive did
};
typedef std::map< std::pair< Int, AsciiString >, ArmyEntry > ArmyCensus;
static ArmyCensus s_armyCensus;

static void countArmies( void )
{
	for (Object *obj = TheGameLogic->getFirstObject(); obj != NULL; obj = obj->getNextObject())
	{
		const Player *owner = obj->getControllingPlayer();
		if (obj->isKindOf( KINDOF_PROJECTILE ) || !owner->isPlayableSide() || owner->isPlayerObserver())
			continue;
		ArmyEntry &entry = s_armyCensus[ std::make_pair( owner->getPlayerIndex(), obj->getTemplate()->getName() ) ];
		if (entry.seen.empty())
		{
			const Object *producer = TheGameLogic->findObjectByID( obj->getProducerID() );
			entry.madeBy = producer ? producer->getTemplate()->getName() : AsciiString( "-" );
		}
		entry.seen.insert( obj->getID() );
	}
}

static void logArmies( void )
{
	for (ArmyCensus::const_iterator it = s_armyCensus.begin(); it != s_armyCensus.end(); ++it)
	{
		const ThingTemplate *thing = TheThingFactory->findTemplate( it->first.second );
		AsciiString shown;
		shown.translate( thing->getDisplayName() );
		DEBUG_LOG(("HEADLESS ARMY %d %d %s from %s cost %d %s\n", it->first.first, (Int)it->second.seen.size(),
							 it->first.second.str(), it->second.madeBy.str(), thing->friend_getBuildCost(), shown.str()));
	}
}

static void updateHeadlessRun( void )
{
	/* -autoskirmish counts as unattended even when it draws.  THREADING-ROADMAP.md section 0 step 4
		 asks for a heavy scenario under a real renderer, and a run that never ends and never writes
		 its numbers down is not a measurement.  This still cannot fire on a game a person started:
		 reaching here needs -headless, -autoskirmish or -netgame, and none of the three is on a menu.

		 -netgame is on that list for the same reason and one of its own: a network game that draws
		 is the only way to photograph anything that only exists between two machines, and until it
		 was here that run had to be -headless to end by itself, which is to say it could not be
		 photographed at all. */
	const Bool unattended = TheGlobalData->m_headless || TheGlobalData->m_autoSkirmishPlayers > 0 ||
													!TheGlobalData->m_netGameHosts.isEmpty() || TheGlobalData->m_directorRecord;

	/* Except that a run with a control socket open is not unattended at all - somebody is driving
		 it from the other end, and tearing the process down the moment a match is decided takes the
		 socket with it.  Whoever is driving says when it ends, by sending "quit".  A -maxframes on the
		 same command line is an end the driver asked for, so that one still fires (a seated -control
		 run given -maxframes 1020 played on to frame 71641); a decision still does not. */
	const Bool controlled = TheGlobalData->m_controlPort > 0;
	if (controlled && TheGlobalData->m_maxGameFrames <= 0)
		return;

	/* -directorrecord films one match.  A replay that runs out, or a match that ends some other way
		 than a decision, goes back to the shell, and the run ends there; the display's teardown
		 finishes the movie. */
	static Bool directorRecordSawMatch = FALSE;
	const Bool scouting = !TheGlobalData->m_directorScoutFile.isEmpty();
	if (!controlled && (TheGlobalData->m_directorRecord || scouting) && !TheGameEngine->getQuitting())
	{
		const Bool inMatch = TheGameLogic->isInGame() && !TheGameLogic->isInShellGame();
		// -directorreplays ends past its last replay, or as soon as its match went another way than the film's
		if (inMatch && TheObserverCamera.isReplaying() && TheObserverCamera.replaysFinished( TheGameLogic->getFrame() ))
		{
			DEBUG_LOG(("-directorreplays: done on frame %u, quitting\n", TheGameLogic->getFrame()));
			TheGameEngine->setQuitting( TRUE );
			return;
		}
		if (inMatch)
		{
			directorRecordSawMatch = TRUE;
		}
		else if (directorRecordSawMatch)
		{
			DEBUG_LOG(("-directorrecord: the match is over, quitting\n"));
			if (scouting)
				TheObserverCamera.finishScout();
			TheGameEngine->setQuitting( TRUE );
			return;
		}
	}

	if (!unattended || !TheGameLogic->isInGame() || TheGameLogic->isInShellGame())
		return;

	static UnsignedInt runStartTime = 0;
	static UnsignedInt runStartFrame = 0;
	static Int peakUnits[ MAX_PLAYER_COUNT ];
	if (runStartTime == 0)
	{
		runStartTime = Clock_Milliseconds();
		runStartFrame = TheGameLogic->getFrame();
		for( Int i = 0; i < MAX_PLAYER_COUNT; ++i )
			peakUnits[ i ] = 0;
		// the shell map and the load did their own pathing; the run's numbers start here
		Pathfinder::resetMatchProfile();
		// and -tracemove with no id picks its unit out of the match, not out of the shell map
		AIUpdate_resetMoveTrace();
		if (TheGlobalData->m_headless && TheGlobalData->m_videoEndFrame > 0)
			DEBUG_LOG(("-video: -headless draws nothing, so there is no video to record\n"));
	}

	const UnsignedInt frame = TheGameLogic->getFrame();

	/* The wall clock restarts on the match's first tick.  The pass that set it is still in frame 0,
		 and a drawn run loads its templates and models after it: 11 s on Twilight Flame with 1,443
		 units, which made a match that ticked 30 a second all along report 26 logic fps. */
	static Bool runClockOnFirstTick = FALSE;
	if (!runClockOnFirstTick && frame > runStartFrame)
	{
		runClockOnFirstTick = TRUE;
		runStartTime = Clock_Milliseconds();
		runStartFrame = frame;
	}

	// -directorrecord's scouting pass: a headless run of the same match counting its fights
	if (scouting)
		TheObserverCamera.scout();

	/* -screenshot <n>: hand the renderer a shot request as the run passes frame n. W3DDisplay only
		 sets a pending flag here and writes the file out of the back buffer on its next draw, so this
		 does something only in a run that is drawing - -autoskirmish without -headless. It is the
		 only way to see what a renderer change did without somebody sitting in front of the machine,
		 which is what half the remaining graphics work needs. The file lands next to the save games
		 as sshotNNN.bmp. */
	static UnsignedInt screenShotRequestedOn = 0;
	if (TheGlobalData->m_screenShotFrame > 0 && screenShotRequestedOn == 0 &&
			frame >= (UnsignedInt)TheGlobalData->m_screenShotFrame)
	{
		screenShotRequestedOn = frame;
		if (TheGlobalData->m_headless)
		{
			DEBUG_LOG(("-screenshot: -headless draws nothing, so there is no picture to save\n"));
		}
		else if (TheDisplay != NULL)
		{
			TheDisplay->takeScreenShot();
			DEBUG_LOG(("-screenshot: asked for one at frame %d\n", frame));
		}
	}

	/* The frame times start a second in, not at frame 0.  The first counted pass carries the tail
		 of the map load and came out at two full seconds, which then *is* the worst frame of the
		 match and buries the 60ms hitch that somebody could actually do something about. */
	if( !theFrameTimesStarted && frame > runStartFrame + LOGICFRAMES_PER_SECOND
			&& frame > TheGlobalData->m_noDraw + LOGICFRAMES_PER_SECOND )		// -jumpToFrame counts from its first drawn second
		startFrameTimeStats();

	/* The biggest army each side ever fielded, sampled once a second.  The end-of-match counts are
		 cumulative and cannot tell an AI that massed and traded evenly from one that trickled units
		 out and lost them one at a time.  Once a second is one walk of each player's object list per
		 second, which is nothing next to the logic frame it rides on. */
	if ((frame % LOGICFRAMES_PER_SECOND) == 0)
	{
		KindOfMaskType nothing;
		nothing.clear();
		for( Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i )
		{
			Player *p = ThePlayerList->getNthPlayer( i );
			if (!p->isPlayableSide() || p->isPlayerObserver())
				continue;
			Int units = p->countObjects( MAKE_KINDOF_MASK( KINDOF_INFANTRY ), nothing ) +
									p->countObjects( MAKE_KINDOF_MASK( KINDOF_VEHICLE ), nothing ) +
									p->countObjects( MAKE_KINDOF_MASK( KINDOF_AIRCRAFT ), nothing );
			if (units > peakUnits[ i ])
				peakUnits[ i ] = units;
		}
		countArmies();
	}

	// -modfactions: whose objects each side is made of, ten seconds in
	if (TheGlobalData->m_modFactions && frame == 300)
	{
		Int total[ MAX_PLAYER_COUNT ] = { 0 }, namespaced[ MAX_PLAYER_COUNT ] = { 0 };
		AsciiString example[ MAX_PLAYER_COUNT ];
		for (Object *obj = TheGameLogic->getFirstObject(); obj != NULL; obj = obj->getNextObject())
		{
			const Int index = obj->getControllingPlayer()->getPlayerIndex();
			++total[ index ];
			if (strchr( obj->getTemplate()->getName().str(), '~' ) != NULL)
			{
				++namespaced[ index ];
				if (example[ index ].isEmpty())
					example[ index ] = obj->getTemplate()->getName();
			}
		}
		for (Int i = 0; i < ThePlayerList->getPlayerCount() && i < MAX_PLAYER_COUNT; ++i)
		{
			Player *p = ThePlayerList->getNthPlayer( i );
			if (!p->isPlayableSide() || p->isPlayerObserver())
				continue;
			DEBUG_LOG(("MODNS frame %d player %d plays %s: %d objects, %d of them a mod's, e.g. %s\n", frame, i,
								 p->getPlayerTemplate()->getName().str(), total[ i ], namespaced[ i ], example[ i ].str()));
		}
	}

	/* A -video range that runs up to or past -maxframes keeps the run alive until its last picture is
		 drawn, which happens on the pass after the logic reaches that frame. */
	Int maxGameFrames = TheGlobalData->m_maxGameFrames;
	if (maxGameFrames > 0 && !TheGlobalData->m_headless && !TheGlobalData->m_directorRecord
			&& TheGlobalData->m_videoEndFrame >= maxGameFrames)
		maxGameFrames = TheGlobalData->m_videoEndFrame + 1;
	if (maxGameFrames > 0)
		maxGameFrames += frameLimitOvershoot();		// a test's overshoot: 0 for every real run

	const char *why = GameEngine_headlessRunResult( frame, controlled ? 0 : TheVictoryConditions->getEndFrame(),
																									maxGameFrames );
	if (why == NULL)
		return;

	/* -directorrecord films on past the decision, so the last player's defeat and the winner's banner
		 are in the movie: it used to stop on the frame the last card fell.  Not past the game's own end,
		 though: the multiplayer scripts' end timer clears the match FRAMES_TO_SHOW_WIN_LOSE_MESSAGE (120)
		 frames after it is decided and drops to the shell, which would leave without these lines.  The
		 decision's own CRC is logged on its frame, the one the scouting pass closed on. */
	static UnsignedInt filmDecidedOn = 0;
	const UnsignedInt FILM_PAST_DECISION_FRAMES = ConvertRetailFrames( 105u );	// game time, like the end timer it has to beat
	if (TheGlobalData->m_directorRecord && strcmp( why, "decided" ) == 0)
	{
		if (filmDecidedOn == 0)
		{
			filmDecidedOn = frame;
			DEBUG_LOG(("-directorrecord: decided on frame %d, CRC 0x%08X, filming %u frames more\n", frame,
								 TheGameLogic->getCRC( CRC_RECALC ), FILM_PAST_DECISION_FRAMES));
		}
		if (frame < filmDecidedOn + FILM_PAST_DECISION_FRAMES)
			return;
	}

	const UnsignedInt wallMs = Clock_Milliseconds() - runStartTime;
	const Real logicFps = wallMs ? (Real)(frame - runStartFrame) * 1000.0f / (Real)wallMs : 0.0f;

	DEBUG_LOG(("HEADLESS RESULT: %s on frame %d (%d frames in %.1fs wall, %.0f logic fps, %.1fx real time)\n",
						 why, frame,
						 frame - runStartFrame, wallMs / 1000.0f, logicFps,
						 logicFps / (Real)TheGameEngine->getFramesPerSecondLimit()));
	//
	// Client bookkeeping an unattended run still has to do: nothing draws, so nothing was retiring
	// particle systems and the count climbed all run (see GameClient::update).  Print it, because a
	// number that is supposed to stay flat is only worth anything if somebody would notice it move.
	//
	DEBUG_LOG(("HEADLESS PARTICLES: %d systems, %d particles\n",
						 TheParticleSystemManager ? TheParticleSystemManager->getParticleSystemCount() : -1,
						 TheParticleSystemManager ? TheParticleSystemManager->getParticleCount() : -1));

	/* The state of every object in the world, in one number, at the frame the run stopped.  Every
		 movement change in PATHFINDING-PLAN.md edits GameLogic, and a change that plays beautifully
		 and desyncs multiplayer is a change that has to be found before it ships, not after somebody
		 fails to join.  Record a fixed-seed match, play its replay back, compare this line: same
		 frame and same CRC means the replay took the same path through the logic, which is the same
		 property a second machine in a network game needs.  One walk of the object list, once, at
		 the end of a run nobody is watching.

		 It is deliberately the recalculated CRC and not the cached one - the cached value is only
		 refreshed on frames a network game asks for it, and a skirmish never asks. */
	DEBUG_LOG(("HEADLESS CRC: 0x%08X at frame %d\n", TheGameLogic->getCRC( CRC_RECALC ), frame));

	// the cheat witness's counts by player index, which an honest match leaves at 0 for everyone
	{
		AsciiString witness;
		for( Int p = 0; p < ThePlayerList->getPlayerCount(); ++p )
		{
			AsciiString one;
			one.format( " p%d=%d", p, TheGameLogic->getBlindOrderCount( p ) );
			witness.concat( one );
		}
		DEBUG_LOG(("HEADLESS CHEATWITNESS: blind%s, crcOdd %d\n", witness.str(), (Int)TheGameLogic->getCrcOddPlayers().size()));
	}

	// What the pathfinder did over the whole match, not just the one frame that ran over budget.
	// A pathing change is argued with these: search count and time say what it cost, `nopath` and
	// `outofcells` say whether it broke anything, `blocked`/`stuck` say whether it actually
	// reduced the traffic jams it was supposed to reduce.
	DEBUG_LOG(("HEADLESS PATHFIND: %s\n", Pathfinder::getMatchProfileReport()));

	/* And under -scenario, how much of the file actually happened.  A scenario whose spawns all
		 failed still plays a match and still writes every number below it, so the run has to say out
		 loud how many orders it managed rather than leaving that to be inferred from the frame time. */
	if (!TheGlobalData->m_scenarioFile.isEmpty())
	{
		DEBUG_LOG(("HEADLESS SCENARIO: %s\n", ScenarioDrill_report()));
		ScenarioDrill_logArrivals();
	}

	/* Stability, which is a different question from speed and is answered by the tail rather than
		 by the average.  These two lines are the ones a stutter complaint is argued with. */
	reportFrameTimeStats();

	/* THREADING-ROADMAP.md 3.1's safety net: "no allocation inside a job" is a rule, and a rule
		 nothing checks is a comment.  allocs must read 0 - anything else means a job took the one
		 global pool lock and serialized the fork it was supposed to spread. */
	// LOGIC-PARALLEL.md: and how often the logic's first parallel pass forked, so a CRC that agrees at
	// every worker count is known not to agree because nothing ran in parallel
	extern void PartitionManager_splitGatherCounts( Int &split, Int &tailsHandedBack, Real &forkMS, Real &mergeMS );
	Int gathersSplit = 0, gatherTails = 0;
	Real gatherForkMS = 0.0f, gatherMergeMS = 0.0f;
	PartitionManager_splitGatherCounts( gathersSplit, gatherTails, gatherForkMS, gatherMergeMS );
	extern void AIUpdate_moodSearchCounts( Int &run, Int &taken, Int &attackMoveRun, Int &attackMoveTaken );
	Int moodSearchesRun = 0, moodSearchesTaken = 0, attackMoveSearchesRun = 0, attackMoveSearchesTaken = 0;
	AIUpdate_moodSearchCounts( moodSearchesRun, moodSearchesTaken, attackMoveSearchesRun, attackMoveSearchesTaken );
	DEBUG_LOG(("HEADLESS JOBS: %d worker threads, %d allocations from a job, %d range gathers split (%d chunk tails walked serially, %.0f ms forked, %.0f ms merging), %d mood searches run ahead (%d attack move), %d taken (%d attack move)\n",
						 JobSystem::workerCount(), JobSystem::workerAllocationCount(), gathersSplit, gatherTails, gatherForkMS, gatherMergeMS,
						 moodSearchesRun, attackMoveSearchesRun, moodSearchesTaken, attackMoveSearchesTaken));

	// LOGIC-THREAD.md phase 1: the handoff cost, and the client calls phase 2 has to take off the tick.
	LogicThread::report();

	// THREADING-ROADMAP.md section 0 step 3.  Only a PERF_TIMERS build has anything to say here.
#ifdef PERF_TIMERS
	PerfGather::dumpSummary();
#endif

	for( Int i = 0; i < ThePlayerList->getPlayerCount(); ++i )
	{
		Player *p = ThePlayerList->getNthPlayer( i );
		// The list also carries the civilian and neutral slots and, with -observer, the camera the
		// run is watched from.  None of them plays, so none of them has a result worth a line.
		if (!p->isPlayableSide() || p->isPlayerObserver())
			continue;

		// The lobby seat and its -teams block, so a batch can add a team's result up without guessing
		// which player index came from which slot.  A player no slot built has neither.
		const Int slot = ThePlayerList->getSlotIndex( i );
		const Int team = (slot >= 0 && TheGameInfo) ? TheGameInfo->getConstSlot( slot )->getTeamNumber() : -1;

		ScoreKeeper *score = p->getScoreKeeper();
		DEBUG_LOG(("HEADLESS PLAYER %d '%s': %s | score %d | money %d earned %d spent | units %d built %d lost %d killed peak %d | buildings %d built %d lost | slot %d team %d | rank %d skill %d\n",
							 i, WideCharAsUtf8( p->getPlayerDisplayName().str() ).str(),
							 TheVictoryConditions->hasAchievedVictory(p) ? "WON" :
								 (TheVictoryConditions->hasSinglePlayerBeenDefeated(p) ? "eliminated" : "alive"),
							 score->calculateScore(),
							 score->getTotalMoneyEarned(), score->getTotalMoneySpent(),
							 score->getTotalUnitsBuilt(), score->getTotalUnitsLost(), score->getTotalUnitsDestroyed(),
							 peakUnits[ i ],
							 score->getTotalBuildingsBuilt(), score->getTotalBuildingsLost(),
							 slot, team, p->getRankLevel(), p->getSkillPoints()));
		// the exchange in money, on a line of its own so the PLAYER line's readers keep matching it
		DEBUG_LOG(("HEADLESS VALUE %d: units worth %d lost, %d killed\n", i,
							 score->getUnitValueLost(), score->getUnitValueDestroyed()));
		// the bank as it stands.  Starting money plus earned minus spent is not it: the score keeper's
		// spent counts buildings and upgrades and never a unit, and that sum read a Hard AI ending on
		// under 2,000 as one sitting on 52,000
		DEBUG_LOG(("HEADLESS BANK %d: %d in the bank\n", i, p->getMoney()->countMoney()));
		if (p->isSkirmishAIPlayer())
			p->logAIPersonaSummary();
	}
	logArmies();

	/* The score screen's graphs as numbers, for whatever reads a match afterwards (the Bot Cup's
		 overlays): every sample, every player's build order and every event, one line each, the
		 player being the list index the PLAYER lines use.  The display name runs to the line's end. */
	static const char *const MATCH_EVENT_WORDS[ MATCH_EVENT_TYPE_COUNT ] = { "built", "fired", "power", "rank", "defeated" };
	for( Int i = 0; i < MAX_PLAYER_COUNT; ++i )
	{
		if (!TheMatchHistory.wasSampled( i ))
			continue;
		for( Int sample = 0; sample < TheMatchHistory.getSampleCount(); ++sample )
			DEBUG_LOG(("HEADLESS HISTORY SAMPLE %d %u %d %d %d %d %d %d\n", i, TheMatchHistory.getSampleFrame( sample ),
								 TheMatchHistory.getValue( sample, i, MATCH_SERIES_EARNED ), TheMatchHistory.getValue( sample, i, MATCH_SERIES_BANK ),
								 TheMatchHistory.getValue( sample, i, MATCH_SERIES_ARMY ), TheMatchHistory.getValue( sample, i, MATCH_SERIES_BUILDINGS ),
								 TheMatchHistory.getValue( sample, i, MATCH_SERIES_POWER ), TheMatchHistory.getValue( sample, i, MATCH_SERIES_LOST )));
		// the money series on a line of their own, so the SAMPLE line's readers keep their columns
		for( Int sample = 0; sample < TheMatchHistory.getSampleCount(); ++sample )
			DEBUG_LOG(("HEADLESS HISTORY WORTH %d %u %d %d %d\n", i, TheMatchHistory.getSampleFrame( sample ),
								 TheMatchHistory.getValue( sample, i, MATCH_SERIES_ARMY_VALUE ), TheMatchHistory.getValue( sample, i, MATCH_SERIES_VALUE_DESTROYED ),
								 TheMatchHistory.getValue( sample, i, MATCH_SERIES_VALUE_LOST )));
		// BUILD is every structure and the first of each unit, UNIT the units after it, UPGRADE the player's upgrades
		const std::vector< MatchBuild > &builds = TheMatchHistory.getBuilds( i );
		std::vector< const ThingTemplate * > seen;
		for( size_t build = 0; build < builds.size(); ++build )
		{
			const ThingTemplate *thing = builds[ build ].thing;
			if (thing == NULL)
			{
				const UpgradeTemplate *upgrade = TheUpgradeCenter->findUpgradeByKey( builds[ build ].upgrade );
				DEBUG_LOG(("HEADLESS HISTORY UPGRADE %d %u %s\n", i, builds[ build ].frame, upgrade ? upgrade->getUpgradeName().str() : "-"));
				continue;
			}
			const Bool isRepeat = !thing->isKindOf( KINDOF_STRUCTURE ) && std::find( seen.begin(), seen.end(), thing ) != seen.end();
			seen.push_back( thing );
			AsciiString shown;
			shown.translate( thing->getDisplayName() );
			DEBUG_LOG(("HEADLESS HISTORY %s %d %u %s %s\n", isRepeat ? "UNIT" : "BUILD", i, builds[ build ].frame, thing->getName().str(), shown.str()));
		}
	}
	const std::vector< MatchEvent > &events = TheMatchHistory.getEvents();
	for( size_t event = 0; event < events.size(); ++event )
	{
		const MatchEvent &e = events[ event ];
		if (TheMatchHistory.wasSampled( e.player ))
			DEBUG_LOG(("HEADLESS HISTORY EVENT %d %u %s %s %d\n", e.player, e.frame, MATCH_EVENT_WORDS[ e.type ],
								 e.thing ? e.thing->getName().str() : "-", e.rank));
	}

	if (scouting)
		TheObserverCamera.finishScout();

	/* Tear the match down the way the benchmark timer does, so the replay of the run is closed and
		 written rather than left half-flushed by the process going away. */
	if (TheRecorder->getMode() == RECORDERMODETYPE_RECORD)
		TheRecorder->stopRecording();
	/* And without the score screen.  Nobody is sitting in front of an unattended run to read one,
		 and building it crashes the teardown: clearGameData pushes Menus/ScoreScreen.wnd, whose init
		 walks the players and calls TheGameInfo->isSandbox(), and TheGameInfo is gone by then. The
		 crash lands after every HEADLESS line is written, so the numbers of a run were never wrong -
		 the process just died on its way out and handed a script exit code 1 either way. */
	TheGameLogic->clearGameData( FALSE );
	TheGameEngine->setQuitting( TRUE );
}

/* The pacer's debt, and the pass's plan when planOverlappedTick asked for it in front of the draw. */
static Real s_logicAccumMs = 0.0f;
static Bool s_passPlanned = FALSE;
static GameEngine::LogicPassPlan s_passPlan;
static Bool s_passWasFast = FALSE;		///< the last pass ran a logic frame a pass (headless, -turbo, fast-forward, -video): no picture cap
static Bool lastPassWasFast( void ) { return s_passWasFast; }
static UnsignedInt s_frameBeforeOverlap = 0;
static UnsignedInt s_planTimeMs = 0;		///< when the pacer last spent the time since the one before
static Int64 s_planTimeTicks = 0;				///< the same moment on the fine clock, for smooth motion

/* R1, smooth motion: the blend runs from the moment the pass's last tick was due, the pacer's plan time
	 less the debt it still holds.  Stamped when the ticks finished, as it was, a late-game tick of 2 to
	 12 ms moved the stamp by its own length and the picture jumped back and forth by up to 0.6 of a
	 tick.  A network game holds no debt, so its stamp is the plan time, and its ticks come at the
	 network's rate.  Fast mode runs one tick a pass however long it takes: no tick length to blend over. */
static void noteLogicTickDue( Int logicFps, Bool fastMode, Bool networkPaced )
{
	Real msPerTick = 0.0f;
	if (networkPaced)
	{
		// the frame that just ran may have ended the match and taken the network with it
		const UnsignedInt rate = TheNetwork != NULL ? TheNetwork->getFrameRate() : 0;
		msPerTick = rate > 0 ? 1000.0f / (Real)rate : 0.0f;
	}
	else if (logicFps > 0 && !fastMode)
		msPerTick = 1000.0f / (Real)logicFps;
	s_msPerLogicTick = msPerTick;
	s_lastTickDueTicks = s_planTimeTicks - (Int64)( (double)s_logicAccumMs * (double)Clock_Ticks_Per_Second() / 1000.0 );
}

void GameEngine::planLogicPass( LogicPassPlan &plan )
{
	// Fast-forward modes run a logic frame on every call; otherwise logic ticks at
	// m_maxFPS Hz of wall clock, however fast the client/renderer above is running.
#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	Bool fastMode = TheGlobalData->m_TiVOFastMode;
#else
	Bool fastMode = TheGlobalData->m_TiVOFastMode && TheGameLogic->isInReplayGame();
#endif
	fastMode = fastMode || TheTacticalView->getTimeMultiplier() > 1 || TheScriptEngine->isTimeFast();

	/* Space in a mission's scripted scene: the scene a logic frame a pass until it hands the controls back.
		 A single-player mission alone, so no network owns the clock (CutsceneSkip_available). */
	fastMode = fastMode || CutsceneSkip_active();

	/* -headless has no picture to pace the tick against and nobody watching it go by, so it runs
		 a logic frame every pass and the match plays out as fast as the machine manages.  Same
		 branch as fast-forward, different reason: this one is not a cheat, it is the whole point
		 of an unattended run. */
	fastMode = fastMode || TheGlobalData->m_headless;

	/* -jumpToFrame n: undrawn and as fast as the machine goes up to frame n, then paced.  EA's loop
		 ran a tick a pass anyway; paced on the wall clock, jumping to minute 24 took 24 minutes. */
	fastMode = fastMode || TheGlobalData->m_noDraw > TheGameLogic->getFrame();

	// a replay runs through the countdown its match started with, undrawn
	fastMode = fastMode || ( TheGameLogic->isInReplayGame() && TheGameLogic->isOpeningHeld() );

	/* -directorreplays: the whole match a logic frame a pass, undrawn but for the replays and the lead
		 drawn before each, as fast as the machine goes. */
	fastMode = fastMode || TheObserverCamera.isReplaying();

	/* -turbo: the same for a run that draws, unless a network owns the clock.  A -wav recording does
		 not: its mix moves with the logic frames, not the wall clock (updateSoundCapture).  The five seconds before a -screenshot run at the real rate.  Taken straight out of
		 fast-forward, a shot differed from its own repeat on 5.6% of the pixels; settled first, on
		 0.01%, where two paced runs differ on 0.1%. */
	const Int TURBO_SETTLE_FRAMES = 5 * LOGICFRAMES_PER_SECOND;
	const Int turboFrame = (Int)TheGameLogic->getFrame();
	const Bool turboSettling = TheGlobalData->m_screenShotFrame > 0
		&& turboFrame + TURBO_SETTLE_FRAMES >= TheGlobalData->m_screenShotFrame
		&& turboFrame <= TheGlobalData->m_screenShotFrame;
	fastMode = fastMode || ( TheGlobalData->m_turbo && !turboSettling && TheNetwork == NULL );

	/* -video: one logic frame a pass across the range being recorded, so the draw in front of each
		 logic frame is the one picture of it.  Paced by the wall clock, a pass that fell behind would
		 run two logic frames back to back and the video would jump over one. */
	fastMode = fastMode || isVideoPass();

	static UnsignedInt prevLogicTime = Clock_Milliseconds();
	UnsignedInt now = Clock_Milliseconds();
	Real elapsedMs = (Real)(now - prevLogicTime);
	prevLogicTime = now;
	s_planTimeMs = now;
	s_planTimeTicks = Clock_Ticks();

	const Bool logicMayRun =
			((TheNetwork == NULL && !TheGameLogic->isGamePaused()) || (TheNetwork && TheNetwork->isFrameDataReady()));

	Bool logicFrameDue;
	Bool mayCatchUp = FALSE;
	const Bool networkPaced = TheNetwork != NULL && TheNetwork->isPacingLogicFrames();
	if (networkPaced)
	{
		// A network game already has a clock: Network::timeForNewFrame() paces the tick against
		// the negotiated frame rate and only then publishes the frame's commands.  Gating a
		// second time here against m_maxFPS beats two independent clocks against each other -
		// a frame needs both to say yes, so the effective rate settles *below* either one and
		// drifts, which is a systematic multiplayer-only slowdown.  Let the network own it and
		// keep the accumulator clean for when the game drops back to single player.
		//
		// It owns the debt as well.  Each logic frame this machine manages a second is what it
		// reports to the room, and the room runs at the slowest report, so a pass that ran one
		// logic frame per picture made a slow graphics card everybody's frame rate: 60ms of
		// drawing on one of two machines held both at 15 logic frames a second.  This one runs
		// ahead in this machine's own simulation by as many frames as the network has ready
		// and due, and headless is here too, since the network paces it all the same.
		s_logicAccumMs = 0.0f;
		logicFrameDue = TRUE;
		mayCatchUp = TRUE;
	}
	else if (fastMode)
	{
		s_logicAccumMs = 0.0f;
		// -recordfps: a recorded frame is drawn as many times as it has pictures, the logic waiting
		// for the last of them.  A paused game draws its last picture again
		if (logicMayRun)
			s_videoPicture = (s_videoPicture + 1) % GameEngine_videoPictures();
		logicFrameDue = s_videoPicture == 0;
	}
	else
	{
		logicFrameDue = GameEngine_isLogicFrameDue(s_logicAccumMs, elapsedMs, pacedFramesPerSecond( m_maxFPS ));
		// Fast mode means exactly one logic frame per call, by its own definition.
		mayCatchUp = (m_maxFPS > 0);
	}

	/* -control's step holds an offline match in lockstep: no clock, the frames a step asks for run back
		 to back and nothing runs between steps.  Never a network game; step refuses one. */
	if (ControlServer_isLockstep() && !networkPaced)
	{
		s_logicAccumMs = 0.0f;
		fastMode = TRUE;
		logicFrameDue = ControlServer_stepFramesOwed() > 0;
		mayCatchUp = TRUE;
	}

	if (!logicMayRun)
	{
		// A paused game, or one waiting on the network, is not falling behind - it is stopped.
		// Drop the debt so resuming does not open with a catch-up burst.
		s_logicAccumMs = 0.0f;
	}

	plan.fastMode = fastMode;
	plan.mayRun = logicMayRun;
	plan.due = logicFrameDue;
	plan.mayCatchUp = mayCatchUp;
	plan.networkPaced = networkPaced;
}

/* LOGIC-THREAD.md phase 3, step 3b.  The pass that overlaps: the client update up to the draw, then
	 here the message stream and the pacer, which a pass that does not overlap runs after the client
	 update; then the draw's sync point, and the tick goes to the logic thread as the overlap window
	 opens (LogicThread::OverlapWindow).  A network game keeps its own order (phase 5), the network's
	 update between the message stream and the pacer that asks it whether a frame is ready, and the
	 catch-up ticks after the draw stay serialised with both in front of each.  A -video pass stays out:
	 planned here, the pacer moved the -recordfps picture on in front of the draw, and the picture that
	 should have opened the next frame was drawn on the old one, numbered as a picture already taken and
	 dropped: one picture of every recorded frame, half of them at -recordfps 120.  A tick beside the
	 draw would move the frame the picture is numbered by while it is drawn. */
Bool GameEngine::planOverlappedTick( void )
{
	// a -control step runs its frames back to back after the draw, in planLogicPass's lockstep branch
	if (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame()
			|| TheGameLogic->isLoadingMap() || isVideoPass() || ControlServer_isLockstep())
		return FALSE;
#ifdef DEBUG_CRC
	// VERIFY_CRC's two CRCs stand round the client update, and a tick beside its draw would be inside them
	if (g_verifyClientCRC)
		return FALSE;
#endif

	TheMessageStream->propagateMessages();
	// Alt-F4's instant quit clears the game from inside the message stream, the network with it
	if (!TheGameLogic->isInGame())
		return FALSE;
	if (TheNetwork != NULL)
		TheNetwork->UPDATE();
	planLogicPass( s_passPlan );
	s_passPlanned = TRUE;
	s_frameBeforeOverlap = TheGameLogic->getFrame();
	return s_passPlan.mayRun && s_passPlan.due;
}

/* The pacer's next tick is due once its debt and the time since it last looked make a whole tick:
	 GameEngine_isLogicFrameDue, asked without spending anything. */
Real GameEngine::msUntilNextTickDue( void )
{
	if (!s_passPlanned || s_passPlan.fastMode || s_passPlan.networkPaced || m_maxFPS <= 0)
		return 0.0f;
	return 1000.0f / pacedFramesPerSecond( m_maxFPS ) - s_logicAccumMs - (Real)( Clock_Milliseconds() - s_planTimeMs );
}

Bool GameEngine::isPassPacedByClock( void )
{
	return s_passPlanned && !s_passPlan.fastMode && !s_passPlan.networkPaced && m_maxFPS > 0;
}

Real GameEngine_msSincePassStart( void )
{
	const Int64 now = Clock_Ticks();
	return engineElapsedMS( thePassStart, now );
}

void GameEngine::update( void )
{
	USE_PERF_TIMER(GameEngine_update)
	sampleLogicRate();
	{
#ifdef DEBUG_LOGGING
		static Int fpsFrames = 0;
		static Real fpsClientTotal = 0.0f, fpsClientMax = 0.0f;
		static Real fpsLogicTotal = 0.0f, fpsLogicMax = 0.0f;
		static Int fpsLogicTicks = 0, fpsCatchupPasses = 0, fpsNoTickPasses = 0;
		static Real fpsNoTickClientTotal = 0.0f;
		static UnsignedInt fpsWindowStart = Clock_Milliseconds();
		static Real fpsRadarTotal = 0.0f, fpsAudioTotal = 0.0f, fpsDrawTotal = 0.0f, fpsDrawMax = 0.0f;
		static Real fpsSceneTotal = 0.0f, fpsUITotal = 0.0f, fpsPostTotal = 0.0f, fpsWinTotal = 0.0f;
		static Real fpsShadowTotal = 0.0f, fpsFillTotal = 0.0f, fpsTranslucentTotal = 0.0f;
		static Real fpsPostChainTotal = 0.0f, fpsIconTotal = 0.0f;
		static Real fpsSortTotal = 0.0f, fpsCopyTotal = 0.0f, fpsSortDrawTotal = 0.0f;
		static Int fpsCasterTotal = 0;
		static UnsignedInt fpsShadowDrawTotal = 0, fpsSceneDrawTotal = 0, fpsTranslucentDrawTotal = 0;
		static UnsignedInt fpsSortEntryTotal = 0, fpsOnScreenTotal = 0;
		Int64 tClientStart, tClientEnd, tLogicStart, tLogicEnd, tRadarEnd, tAudioEnd;
		Real clientMS = 0.0f, logicMS = 0.0f, radarMS = 0.0f, audioMS = 0.0f;
		Int logicTicks = 0;
		TheClientDrawMS = TheSceneDrawMS = TheUIDrawMS = TheUIPostDrawMS = TheWindowRepaintMS = 0.0f;
		TheOverlapWindowMS = 0.0f;
		TheParticleUpdateMS = TheParticleFillMS = TheTranslucentMS = 0.0f;
		TheTranslucentDraws = TheSortingPolygonsRefused = TheParticlesPastGroupLimit = 0;
		TheShadowMapMS = ThePostChainMS = TheIconDrawMS = 0.0f;
		TheSortingSortMS = TheSortingCopyMS = TheSortingDrawMS = 0.0f;
		TheSortingEntries = 0;
		TheShadowMapCasters = 0;
		TheShadowMapDraws = TheSceneDrawCalls = 0;
		theShadowNotedMS = 0.0f;
		theShadowNotedCasters = 0;
		theShadowNotedDraws = 0;
		tClientStart = Clock_Ticks();
#endif

		{

			// VERIFY CRC needs to be in this code block.  Please to not pull TheGameLogic->update() inside this block.
			VERIFY_CRC

			/* The drawing, the camera and the radar ask logic objects how high they are (a jet's pitch, a
				 track mark, the follow camera), and the first question after a move used to store the answer
				 in the object, on this machine only. A stored height is moved by a later setPositionZ instead
				 of measured again, so a seat that drew a jet could carry a different height into logic than
				 one that did not. Asked from here the height is measured and not stored (Thing::CachePeek). */
			Thing::CachePeek clientReadsLeaveNoCache;

			TheRadar->UPDATE();
#ifdef DEBUG_LOGGING
			tRadarEnd = Clock_Ticks();
			GameEngine_noteParkMS( PARK_RADAR, engineElapsedMS( tClientStart, tRadarEnd ) );
#endif

			/// @todo Move audio init, update, etc, into GameClient update

			TheAudio->UPDATE();
#ifdef DEBUG_LOGGING
			tAudioEnd = Clock_Ticks();
			GameEngine_noteParkMS( PARK_AUDIO, engineElapsedMS( tRadarEnd, tAudioEnd ) );
#endif
			TheGameClient->UPDATE();
			if (TheGlobalData->m_drawDelayMS > 0)
			{
				// The jitter is the performance counter's low bits: client side, and no random stream
				// either half of the game draws from is touched.
				Int64 now;
				now = Clock_Ticks();
				const Int jitter = TheGlobalData->m_drawDelayJitterMS > 0
					? (Int)( now % ( TheGlobalData->m_drawDelayJitterMS + 1 ) ) : 0;
				sleepMilliseconds( TheGlobalData->m_drawDelayMS + jitter );
			}
			/* A network frame that comes due during a short draw waits for the next pass's sync point, a
				 millisecond away, and runs beside the next render.  One that comes due during a long draw
				 is asked for now: left to the next pass, this pass ran no frame at all, the rate this
				 machine reports fell, and a seat drawing 130 ms took the room from 22 frames a second to 14. */
			if (s_passPlanned && TheNetwork != NULL && !(s_passPlan.mayRun && s_passPlan.due)
					&& Clock_Milliseconds() - s_planTimeMs > 1000u / TheNetwork->getFrameRate())
				s_passPlanned = FALSE;
			// planOverlappedTick ran these two in front of the draw on a pass that may overlap
			if (!s_passPlanned)
				TheMessageStream->propagateMessages();

#ifdef ZH_ONLINE
			OnlineBridge_Tick();
#endif

			if (TheNetwork != NULL && !s_passPlanned)
			{
				TheNetwork->UPDATE();
			}

			TheCDManager->UPDATE();

			// Reads the command bar and the local player, writes a keyboard frame
			// for the Chroma worker to pick up.  Client only, never touches logic.
			updateChromaKeyboard();
		}
#ifdef DEBUG_LOGGING
		tClientEnd = Clock_Ticks();
		clientMS = engineElapsedMS( tClientStart, tClientEnd );
		radarMS = engineElapsedMS( tClientStart, tRadarEnd );
		audioMS = engineElapsedMS( tRadarEnd, tAudioEnd );
#endif


		// the pacer, asked once a pass: here, or in front of the draw by planOverlappedTick
		LogicPassPlan plan;
		if (s_passPlanned)
			plan = s_passPlan;
		else
			planLogicPass( plan );
		s_passPlanned = FALSE;
		const Bool fastMode = plan.fastMode;
		s_passWasFast = fastMode;
		const Bool networkPaced = plan.networkPaced;
		const Bool mayCatchUp = plan.mayCatchUp;
		// LOGIC-THREAD.md phase 3, step 3b: this pass's first tick ran beside the render and was flushed
		// at the end of the draw
		const Bool overlapped = LogicThread::takeOverlappedTick();

		if (plan.mayRun && plan.due)
		{
#ifdef DEBUG_LOGGING
			tLogicStart = Clock_Ticks();
#endif
			// Pay off the wall clock's debt.  Every pass after the first is a logic frame this call
			// already owes, and it runs without a client pass in front of it: a render frame is what
			// gets dropped so that game speed stays put when the frame rate does not.  Both the loop
			// count and the pacer's own accumulator cap stop at LOGIC_CATCHUP_MAX_FRAMES, so a logic
			// frame that is itself over budget cannot pull the loop into a spiral.
			Int logicTicksThisPass = 0;
			const Int maxTicksThisPass = GameEngine_logicCatchupMaxFrames( pacedFramesPerSecond( m_maxFPS ) );
			/* Bounded by the clock as well as by the count - see LOGIC_CATCHUP_BUDGET_MS.  Three
				 25ms ticks back to back with no picture in between is the 113ms freeze; one of them
				 plus the render is a dropped frame nobody files a bug about. */
			Int64 tCatchupStart, tCatchupNow;
			tCatchupStart = Clock_Ticks();
			/* The tick beside the render spends the budget like one run here.  Left out, a match behind
				 its clock ran one more tick a pass than with the tick on the main thread, all of them in series after the picture:
				 3.3 against 2.3 ticks, a frame 3 ms longer on average and 5 ms at p99.9. */
			Real tickBesideRenderMS = 0.0f, waitForTickMS = 0.0f;
			if (overlapped)
				LogicThread::takeOverlapTimes( tickBesideRenderMS, waitForTickMS );
			const UnsignedInt frameBeforeTicks = overlapped ? s_frameBeforeOverlap : TheGameLogic->getFrame();
			Real lastTickMS = tickBesideRenderMS;
			for( ;; )
			{
				// TheGameLogic->UPDATE(), on the logic thread; the first of an overlapped
				// pass has run already, beside the render
				if (logicTicksThisPass > 0 || !overlapped)
				{
					Int64 tTickStart, tTickEnd;
					tTickStart = Clock_Ticks();
					LogicThread::runTick();
					tTickEnd = Clock_Ticks();
					lastTickMS = engineElapsedMS( tTickStart, tTickEnd );
				}
				++logicTicksThisPass;

				// -maxframes' frame ends the burst, its CRC logged as it finishes (noteFrameLimit)
				if (noteFrameLimit() && frameLimitOvershoot() == 0)
					break;

				/* -control's step: its frames back to back, no picture between them, until it has had them
					 all.  A long one hands the pass back now and then, so the window keeps answering Windows. */
				if (ControlServer_isLockstep() && !networkPaced)
				{
					const Real LOCKSTEP_BURST_MS = 250.0f;
					tCatchupNow = Clock_Ticks();
					if (ControlServer_stepFramesOwed() <= 0 || !TheGameLogic->isInGame()
							|| engineElapsedMS( tCatchupStart, tCatchupNow ) > LOCKSTEP_BURST_MS)
						break;
					continue;
				}

				if (!mayCatchUp)
					break;
				/* -video: the recorded frames run one a pass (fast mode in planLogicPass), but a burst that
					 started in front of them ran on into them, over frames nobody drew.  The recording then
					 opened a few frames late and every file after was numbered that much early: a laserlook
					 shot on frame 207 sat in the file for 199.  The burst stops on the first one instead. */
				if (!networkPaced && isVideoFrame( (Int)TheGameLogic->getFrame() ))
					break;
				tCatchupNow = Clock_Ticks();
				if (!GameEngine_mayStartAnotherCatchupTick( logicTicksThisPass, maxTicksThisPass,
																									 tickBesideRenderMS + engineElapsedMS( tCatchupStart, tCatchupNow ) ))
					break;
				/* A match that frames fine and is only a little behind held a frame over 16.7 ms for a tick the
					 next pass could run as well: 43% of the passes on Twilight Flame's minute 20.  A network
					 game runs ahead by what it can, or the room falls to this machine's rate. */
				if (!networkPaced && !GameEngine_catchupTickFitsPicture( engineElapsedMS( thePassStart, tCatchupNow ), lastTickMS ))
					break;
				if (networkPaced)
				{
					/* The frame just run may have ended the match, and clearGameData takes the network
						 down with it. */
					if (TheNetwork == NULL)
						break;
					/* A scripted camera move holds the logic for as many updates as the camera takes to
						 finish (freezeTime in GameLogic::update), and the camera only moves on a client
						 pass.  One update a pass is what every machine used to run against it; running
						 several here would make the count depend on how fast this machine draws. */
					if (TheTacticalView->isTimeFrozen())
						break;
					/* What the frame just posted (its CRC, every frame while DEBUG_CRC is on, or a group
						 selection) is sent the way a client pass would send it, before the next frame
						 runs.  The network stamps it with the current logic frame plus the run-ahead, and
						 a machine running one frame a pass stamps it with the frame after the one that
						 posted it; sent a frame later, this machine's CRC would be compared against the
						 others' on another frame and read as a desync.  Asked last, because it has the
						 side effects: it sends and receives, spends a frame of the network clock, and
						 puts the next frame's commands on the list. */
					TheMessageStream->propagateMessages();
					TheNetwork->UPDATE();
					if (!TheNetwork->isFrameDataReady())
						break;
				}
				// Asked last, because it is the one with a side effect: it spends the debt it reports.
				else if (!GameEngine_isLogicFrameDue(s_logicAccumMs, 0.0f, pacedFramesPerSecond( m_maxFPS )))
					break;
			}
			noteLogicTickDue( pacedFramesPerSecond( m_maxFPS ), fastMode, networkPaced );
			// a frame held by a scripted freeze keeps showing its last picture, rather than going back
			// half a frame every other pass; smooth motion shows it whole too, since the update may have
			// moved a model (a script's teleport) that the blend and its restore would put back
			if (TheGameLogic->getFrame() == frameBeforeTicks)
			{
				s_videoPicture = GameEngine_videoPictures() - 1;
				s_msPerLogicTick = 0.0f;
			}
#ifdef DEBUG_LOGGING
			tLogicEnd = Clock_Ticks();
			logicMS = engineElapsedMS( tLogicStart, tLogicEnd );
			logicTicks = logicTicksThisPass;
			// One pass can pay off several ticks of debt; charge the histogram per tick, or a
			// catch-up burst reads as one enormous logic frame that never actually happened.  The tick
			// beside the render is charged at its own length, the pass at the wait for it.
			GameEngine_noteLogicTime( ( logicMS + tickBesideRenderMS ) / (Real)logicTicksThisPass, TheGameLogic->getFrame() );
			logicMS += waitForTickMS;
#endif
		}

		updateHeadlessRun();
		updateShellScreenShot();
		updateFixedCamera();
		updateAutoCamera();
		CinemaDirector_update();
		updateUIDrill();
		updateResDrill();
		updateInputWatch();
		// -control: read whatever came down the socket. What it asks for is carried out on the next
		// logic frame, by ControlServer_runCommands, because that is where making an object is safe.
		ControlServer_poll();

#ifdef DEBUG_LOGGING
		thePassLogicMS = logicMS;
		// the overlapped tick was charged to the pass's first picture when there were more
		thePassLogicTicks = thePassPictures > 0 && overlapped ? logicTicks - 1 : logicTicks;
		if( logicTicks == 0 )
		{
			fpsNoTickPasses++;
			fpsNoTickClientTotal += clientMS;
		}
		fpsFrames++;
		fpsClientTotal += clientMS;
		fpsRadarTotal += radarMS;
		fpsAudioTotal += audioMS;
		fpsDrawTotal += TheClientDrawMS;
		fpsSceneTotal += TheSceneDrawMS;
		fpsUITotal += TheUIDrawMS;
		fpsPostTotal += TheUIPostDrawMS;
		fpsWinTotal += TheWindowRepaintMS;
		fpsShadowTotal += TheShadowMapMS;
		fpsFillTotal += TheParticleFillMS;
		fpsTranslucentTotal += TheTranslucentMS;
		fpsPostChainTotal += ThePostChainMS;
		fpsIconTotal += TheIconDrawMS;
		fpsCasterTotal += TheShadowMapCasters;
		fpsShadowDrawTotal += TheShadowMapDraws;
		fpsSceneDrawTotal += TheSceneDrawCalls;
		fpsTranslucentDrawTotal += TheTranslucentDraws;
		fpsSortTotal += TheSortingSortMS;
		fpsCopyTotal += TheSortingCopyMS;
		fpsSortDrawTotal += TheSortingDrawMS;
		fpsSortEntryTotal += TheSortingEntries;
		if( TheParticleSystemManager )
			fpsOnScreenTotal += TheParticleSystemManager->getOnScreenParticleCount();
		if( theFrameTimesStarted && TheParticleSystemManager )
		{
			const UnsignedInt particles = TheParticleSystemManager->getParticleCount();
			++theParticleCost.m_passes;
			theParticleCost.m_updateMS += TheParticleUpdateMS;
			theParticleCost.m_fillMS += TheParticleFillMS;
			theParticleCost.m_flushMS += TheTranslucentMS - TheParticleFillMS;
			theParticleCost.m_draws += TheTranslucentDraws;
			theParticleCost.m_refusedPolygons += TheSortingPolygonsRefused;
			theParticleCost.m_pastGroupLimit += TheParticlesPastGroupLimit;
			theParticleCost.m_particles += particles;
			theParticleCost.m_onScreen += TheParticleSystemManager->getOnScreenParticleCount();
			if( particles > theParticleCost.m_peakParticles )
				theParticleCost.m_peakParticles = particles;
		}
		if( TheClientDrawMS > fpsDrawMax ) fpsDrawMax = TheClientDrawMS;
		fpsLogicTotal += logicMS;
		fpsLogicTicks += logicTicks;
		if( logicTicks > 1 ) fpsCatchupPasses++;
		if( clientMS > fpsClientMax ) fpsClientMax = clientMS;
		if( logicMS > fpsLogicMax ) fpsLogicMax = logicMS;
		{
			const UnsignedInt nowMS = Clock_Milliseconds();
			const UnsignedInt windowMS = nowMS - fpsWindowStart;
			if( windowMS >= 1000 )
			{
				const Real fps = (Real)fpsFrames * 1000.0f / (Real)windowMS;
				// The sun's depth pass every second of a match, fast or slow, so its cost can be read
				// on a machine that never drops under the gate below.  Under -shadowmapreport only.
				if( TheGlobalData->m_shadowMapReport && TheGameLogic && TheGameLogic->isInGame()
					&& !TheGameLogic->isInShellGame() )
				{
					DEBUG_LOG(("SHADOW WINDOW frame %d: cpu %.2f ms, %.0f casters, %.0f draws a picture\n",
									 TheGameLogic->getFrame(), fpsShadowTotal / fpsFrames,
									 (Real)fpsCasterTotal / fpsFrames, (Real)fpsShadowDrawTotal / fpsFrames));
				}
				if( fps < 50.0f && TheGameLogic && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() )
				{
					// 'hz' is the rate the simulation actually achieved and 'catchup' how many render
					// frames were dropped to hold it there; hz short of m_maxFPS with catchup passes
					// present is the logic side being genuinely over budget, not the pacer.
					DEBUG_LOG(("FPS %.0f over %dms (%d frames, %d hz, %d catchup, logic frame %d) | client avg %.1f max %.1f (render avg %.1f max %.1f [scene %.1f, ui %.1f (post %.1f, win %.1f), present %.1f], radar %.1f, audio %.1f, rest %.1f) | logic avg %.1f max %.1f | unaccounted %.1fms | %d passes without a tick, client avg %.1f\n",
										 fps, (Int)windowMS, fpsFrames,
										 (Int)((Real)fpsLogicTicks * 1000.0f / (Real)windowMS + 0.5f), fpsCatchupPasses,
										 TheGameLogic->getFrame(),
										 fpsClientTotal / fpsFrames, fpsClientMax,
										 fpsDrawTotal / fpsFrames, fpsDrawMax,
										 fpsSceneTotal / fpsFrames, fpsUITotal / fpsFrames,
										 fpsPostTotal / fpsFrames,
										 fpsWinTotal / fpsFrames,
										 ( fpsDrawTotal - fpsSceneTotal - fpsUITotal ) / fpsFrames,
										 fpsRadarTotal / fpsFrames, fpsAudioTotal / fpsFrames,
										 ( fpsClientTotal - fpsDrawTotal - fpsRadarTotal - fpsAudioTotal ) / fpsFrames,
										 fpsLogicTotal / fpsFrames, fpsLogicMax,
										 (Real)windowMS - fpsClientTotal - fpsLogicTotal,
										 fpsNoTickPasses, fpsNoTickPasses ? fpsNoTickClientTotal / fpsNoTickPasses : 0.0f));
					DEBUG_LOG(("SCENE SPLIT frame %d: shadow %.1f ms, %d casters, %u shadow draws | fill %.1f translucent %.1f (%u draws) | sort %.1f copy %.1f draw %.1f (%u entries, %u on screen) | icons %.1f | postchain %.1f | scene draws %u\n",
										 TheGameLogic->getFrame(),
										 fpsShadowTotal / fpsFrames, fpsCasterTotal / fpsFrames, fpsShadowDrawTotal / fpsFrames,
										 fpsFillTotal / fpsFrames, fpsTranslucentTotal / fpsFrames,
										 fpsTranslucentDrawTotal / fpsFrames,
										 fpsSortTotal / fpsFrames, fpsCopyTotal / fpsFrames, fpsSortDrawTotal / fpsFrames,
										 fpsSortEntryTotal / fpsFrames, fpsOnScreenTotal / fpsFrames,
										 fpsIconTotal / fpsFrames, fpsPostChainTotal / fpsFrames,
										 fpsSceneDrawTotal / fpsFrames));
				}
				fpsFrames = 0;
				fpsLogicTicks = fpsCatchupPasses = fpsNoTickPasses = 0;
				fpsNoTickClientTotal = 0.0f;
				fpsClientTotal = fpsLogicTotal = 0.0f;
				fpsRadarTotal = fpsAudioTotal = fpsDrawTotal = fpsDrawMax = 0.0f;
				fpsSceneTotal = fpsUITotal = fpsPostTotal = fpsWinTotal = 0.0f;
				fpsShadowTotal = fpsFillTotal = fpsTranslucentTotal = 0.0f;
				fpsPostChainTotal = fpsIconTotal = 0.0f;
				fpsSortTotal = fpsCopyTotal = fpsSortDrawTotal = 0.0f;
				fpsCasterTotal = 0;
				fpsShadowDrawTotal = fpsSceneDrawTotal = fpsTranslucentDrawTotal = 0;
				fpsSortEntryTotal = fpsOnScreenTotal = 0;
				fpsClientMax = fpsLogicMax = 0.0f;
				fpsWindowStart = nowMS;
			}
		}
#endif

	}	// end perfGather

}

// Horrible reference, but we really, really need to know if we are windowed.
extern bool DX8Wrapper_IsWindowed;
#if defined(_WIN32)
extern HWND ApplicationHWnd;
#endif

/* The picture cap (GitHub #149, #153): the rate a pass may present at, 0 for none.  An uncapped
	 picture held a card at 100% and 86 C, and the main menu, which draws next to nothing, ran it
	 hottest.  A match holds the FrameRateLimit row, and so does the shell once the player picks a
	 limit; Off leaves the shell at 60, the one place where Off still caps (a v4.1.0 player read the
	 old shell's fixed 60 as a lock the menu could not change).  Never under the logic's own rate, so
	 a pass a tick is always there to be had; the pacer runs
	 the ticks on the wall clock and catches up in a pass, and a wait outside it moves none of them.
	 None at all for -noFPSLimit and for a pass that ran a logic frame a pass (-headless, -turbo, a
	 replay's fast-forward, -video): those want every pass they can get. */
static const Int SHELL_FRAME_RATE_CAP = 60;

static Int renderCapFramesPerSecond( Int logicFps )
{
	if (TheGlobalData->m_noFrameRateCap || TheGlobalData->m_headless || TheGlobalData->m_turbo || s_passWasFast)
		return 0;
	Int fps = frameRateLimitForLevel( TheGlobalData->m_frameRateLimit );
	if (fps == 0 && (!TheGameLogic->isInGame() || TheGameLogic->isInShellGame()))
		fps = SHELL_FRAME_RATE_CAP;
	if (fps > 0 && fps < logicFps)
		fps = logicFps;
	return fps;
}

/* Hold the thread until the tick clock reads `deadline`.  A sleep cannot hit a point in time: Sleep(1)
	 under a 1 ms timer period still ends anywhere up to 2 ms late, a whole eighth of a 144 Hz picture.
	 So the wait sleeps to a millisecond short of it on a high resolution waitable timer (Windows 10
	 1803 on; an older Windows gets the plain one), then yields the thread until the clock gets there. */
#if defined(_WIN32) && !defined(CREATE_WAITABLE_TIMER_HIGH_RESOLUTION)
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

static void sleepForTicks( Int64 sleepTicks )
{
	const Int64 perSecond = Clock_Ticks_Per_Second();
	if (sleepTicks > 0)
	{
#if defined(_WIN32)
		static HANDLE timer = NULL;
		if (timer == NULL)
			timer = CreateWaitableTimerExW( NULL, NULL, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS );
		if (timer == NULL)
			timer = CreateWaitableTimerW( NULL, TRUE, NULL );
		LARGE_INTEGER due;
		due.QuadPart = -(LONGLONG)( sleepTicks * 10000000 / perSecond );	// relative, in 100 ns
		SetWaitableTimer( timer, &due, 0, NULL, NULL, FALSE );
		WaitForSingleObject( timer, INFINITE );
#else
		std::this_thread::sleep_for( std::chrono::nanoseconds( sleepTicks * 1000000000 / perSecond ) );
#endif
	}
}

static void waitForTicks( Int64 deadline )
{
	sleepForTicks( deadline - Clock_Ticks() - Clock_Ticks_Per_Second() / 1000 );
	while (Clock_Ticks() < deadline)
		std::this_thread::yield();
}

/** Wait out what is left of this picture's share of a second, after the present and before the next
	* pass reads the input.  The next deadline steps on from the last, so a picture that ran late is
	* paid back by the next one's shorter wait; one more than a whole picture late starts the count again. */
static void waitForRenderCap( Int logicFps )
{
	static Int64 s_nextPicture = 0;
	static Int s_loggedCap = -1;
	const Int fps = renderCapFramesPerSecond( logicFps );
	if (fps != s_loggedCap)
	{
		DEBUG_LOG(( "RENDER CAP %d pictures a second%s\n", fps, fps == 0 ? " (none)" : "" ));
		s_loggedCap = fps;
	}
	if (fps <= 0)
	{
		s_nextPicture = 0;
		return;
	}
	const Int64 period = Clock_Ticks_Per_Second() / fps;
	const Int64 now = Clock_Ticks();
	if (s_nextPicture == 0 || now - s_nextPicture > period)
		s_nextPicture = now;
	else if (now < s_nextPicture)
	{
		/* A network game read and wrote its socket once a pass, so the cap's wait held every packet,
			 acks too, for what was left of the picture: up to 17 ms a hop at 60, in the srtt and so in
			 the run-ahead, and never seen by a -noFPSLimit measurement.  The wait goes in millisecond
			 slices with the socket serviced between them (Network::serviceSockets), the first one as
			 the wait begins, which announces the frame the pass just ran. */
		if (TheNetwork != NULL)
		{
			const Int64 ms = Clock_Ticks_Per_Second() / 1000;
			for (Int64 t = now; s_nextPicture - t > 2 * ms; t = Clock_Ticks())
			{
				TheNetwork->serviceSockets();
				sleepForTicks( ms );
			}
		}
		waitForTicks( s_nextPicture );
	}
	s_nextPicture += period;
}

/** -----------------------------------------------------------------------------------------------
 * The "main loop" of the game engine. It will not return until the game exits.
 */
void GameEngine::execute( void )
{
	UnsignedInt prevLoopTime = Clock_Milliseconds();
#if defined(_DEBUG) || defined(_INTERNAL)
	UnsignedInt startTime = Clock_Milliseconds() / 1000;
#endif

	// pretty basic for now
	while( !m_quitting )
	{
		Real thisFrameMS = 0.0f;		// how long this pass took, for the stutter report at the bottom

		GameDataGoneCheck();		// the game's drive went away under another thread's read: stop here (Debug.h)

		//if (TheGlobalData->m_vTune)
		{
#ifdef PERF_TIMERS
			PerfGather::resetAll();
#endif
		}

		{

#if defined(_DEBUG) || defined(_INTERNAL)
			{
				// enter only if in benchmark mode
				if (TheGlobalData->m_benchmarkTimer > 0)
				{
					UnsignedInt currentTime = Clock_Milliseconds() / 1000;
					if (TheGlobalData->m_benchmarkTimer < currentTime - startTime)
					{
						if (TheGameLogic->isInGame())
						{
							if (TheRecorder->getMode() == RECORDERMODETYPE_RECORD)
							{
								TheRecorder->stopRecording();
							}
							TheGameLogic->clearGameData();
						}
						TheGameEngine->setQuitting(TRUE);
					}
				}
			}
#endif
			
			{
				/* The whole pass, which is what the eye is on: everything between one picture and
					 the next, not just the parts somebody remembered to instrument.  Two
					 QueryPerformanceCounter reads a frame, which is why this is not behind a switch. */
				Int64 tFrameStart, tFrameEnd;
				tFrameStart = Clock_Ticks();
				thePassStart = tFrameStart;
				thePassPictures = 0;
				try
				{
					// compute a frame
					update();
				}
				catch (const INIException &e)
				{
					// Release CRASH doesn't return, so don't worry about executing additional code.
					if (e.mFailureMessage)
						RELEASE_CRASH((e.mFailureMessage));
					else
						RELEASE_CRASH(("Uncaught Exception in GameEngine::update"));
				}
				catch (...)
				{
					// before anything below throws again and pushes the thrower out of the ring
					logRecentThrows();
					// try to save info off
					try
					{
						if (TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_RECORD && TheRecorder->isMultiplayer())
							TheRecorder->cleanUpReplayFile();
					}
					catch (...)
					{
					}
					/* A C++ throw carries no exception record, so the report's "Last error" stayed empty
						 and named nothing (crash reports 1194 and 1198, both Shockwave Chaos matches).  Say
						 what was thrown; a fault the SEH translator dumped keeps the old reason. */
					char why[ 160 ];
					try
					{
						throw;
					}
					catch (ErrorCode ec)
					{
						if (ec == ERROR_OUT_OF_MEMORY)
						{
							ReleaseCrashOutOfMemory("GameEngine::update");
						}
						snprintf( why, sizeof(why), "Uncaught ErrorCode 0x%08x in GameEngine::update", (UnsignedInt)ec );
					}
					// The INI_* codes are an unnamed enum, so the ErrorCode catch does not take them: a
					// module meeting data it cannot use threw one at a mod's map load (reports 1893-1899).
					catch (decltype(INI_INVALID_DATA) code)
					{
						snprintf( why, sizeof(why), "Uncaught INI error 0x%08x in GameEngine::update: game data (a mod's INI?) names something that is not there or cannot be used", (UnsignedInt)code );
					}
					catch (XferStatus status)
					{
						snprintf( why, sizeof(why), "Uncaught Xfer error %d in GameEngine::update: an object could not be saved or loaded", (Int)status );
					}
					catch (const std::exception &e)
					{
						snprintf( why, sizeof(why), "Uncaught std::exception in GameEngine::update: %s", e.what() );
					}
					catch (...)
					{
						snprintf( why, sizeof(why), "Uncaught Exception in GameEngine::update" );
					}
					RELEASE_CRASH((why));
				}	// catch
				tFrameEnd = Clock_Ticks();
				// from the last picture an earlier part of the pass presented, if it presented any
				thisFrameMS = engineElapsedMS( thePassStart, tFrameEnd );
				GameEngine_noteFrameTime( thisFrameMS,
																	TheGameLogic ? TheGameLogic->getFrame() : 0 );
			}	// perf

			{
				// Game speed stays constant because the logic tick is paced by wall clock inside
				// update(), whatever the picture rate, and AnimateWindowManager::update paces the
				// menus' animations off the wall clock too.  So the only wait in the loop is the
				// picture cap's, outside the pass: the logic thread is idle by now, the overlapped
				// tick having been flushed at the end of the draw.
				waitForRenderCap( m_maxFPS );
				/* The window's messages are the mouse (Win32Mouse buffers what the window procedure
					 hands it), and they were pumped before the cap's wait: a click in the wait sat in the
					 queue through the whole next pass and was drawn a picture late, up to 17 ms at 60.
					 Pumped after it now, and after the wait for room in the present queue, so the pass
					 reads input no older than the picture it goes into. */
				if (TheDisplay != NULL)
					TheDisplay->waitForFrameQueue();
				serviceWindowsOS();
				prevLoopTime = Clock_Milliseconds();

		#if defined(_DEBUG) || defined(_INTERNAL)
				// I'm disabling this in internal because many people need alt-tab capability.  If you happen to be
				// doing performance tuning, please just change this on your local system. -MDC
				if (TheTacticalView->getTimeMultiplier()<=1 && !TheScriptEngine->isTimeFast())
					sleepMilliseconds(1); // give everyone else a tiny time slice.
		#endif
			}

		}	// perfgather for execute_loop

#ifdef PERF_TIMERS
		if (!m_quitting && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isGamePaused())
		{
			PerfGather::accumulateFrame(thisFrameMS);
			PerfGather::dumpAll(TheGameLogic->getFrame());
			PerfGather::displayGraph(TheGameLogic->getFrame());
			PerfGather::resetAll();
		}
#endif

	}

}

/** -----------------------------------------------------------------------------------------------
	* Factory for the message stream
	*/
MessageStream *GameEngine::createMessageStream( void )
{
	// if you change this update the tools that use the engine systems
	// like GUIEdit, it creates a message stream to run in "test" mode
	return MSGNEW("GameEngineSubsystem") MessageStream;
}

//-------------------------------------------------------------------------------------------------
FileSystem *GameEngine::createFileSystem( void )
{
	return MSGNEW("GameEngineSubsystem") FileSystem;
}

//-------------------------------------------------------------------------------------------------
Bool GameEngine::isMultiplayerSession( void )
{
	return TheRecorder->isMultiplayer();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
#define CONVERT_EXEC1	"..\\Build\\nvdxt -list buildDDS.txt -dxt5 -full -outdir Art\\Textures > buildDDS.out"

void updateTGAtoDDS()
{
	// Here's the scoop. We're going to traverse through all of the files in the Art\Textures folder
	// and determine if there are any .tga files that are newer than associated .dds files. If there 
	// are, then we will re-run the compression tool on them.
	
	File *fp = TheLocalFileSystem->openFile("buildDDS.txt", File::WRITE | File::CREATE | File::TRUNCATE | File::TEXT);
	if (!fp) {
		return;
	}

	FilenameList files;
	TheLocalFileSystem->getFileListInDirectory("Art\\Textures\\", "", "*.tga", files, TRUE);
	FilenameList::iterator it;
	for (it = files.begin(); it != files.end(); ++it) {
		AsciiString filenameTGA = *it;
		AsciiString filenameDDS = *it;
		FileInfo infoTGA;
		TheLocalFileSystem->getFileInfo(filenameTGA, &infoTGA);

		// skip the water textures, since they need to be NOT compressed
		filenameTGA.toLower();
		if (strstr(filenameTGA.str(), "caust"))
		{
			continue;
		}
		// and the recolored stuff.
		if (strstr(filenameTGA.str(), "zhca"))
		{
			continue;
		}

		// replace tga with dds
		filenameDDS.removeLastChar();	// a
		filenameDDS.removeLastChar();	// g
		filenameDDS.removeLastChar();	// t
		filenameDDS.concat("dds");

		Bool needsToBeUpdated = FALSE;
		FileInfo infoDDS;
		if (TheFileSystem->doesFileExist(filenameDDS.str())) {
			TheFileSystem->getFileInfo(filenameDDS, &infoDDS);
			if (infoTGA.timestampHigh > infoDDS.timestampHigh || 
					(infoTGA.timestampHigh == infoDDS.timestampHigh && 
					 infoTGA.timestampLow > infoDDS.timestampLow)) {
				needsToBeUpdated = TRUE;
			}
		} else {
			needsToBeUpdated = TRUE;
		}

		if (!needsToBeUpdated) {
			continue;
		}

		filenameTGA.concat("\n");
		fp->write(filenameTGA.str(), filenameTGA.getLength());
	}

	fp->close();

	system(CONVERT_EXEC1);
}

//-------------------------------------------------------------------------------------------------
// System things

// If we're using the Wide character version of MessageBox, then there's no additional
// processing necessary. Please note that this is a sleazy way to get this information,
// but pending a better one, this'll have to do.
#if defined(_WIN32)
extern const Bool TheSystemIsUnicode = (((void*) (::MessageBox)) == ((void*) (::MessageBoxW)));
#else
extern const Bool TheSystemIsUnicode = TRUE;		// every text API off Windows takes Unicode (UTF-8)
#endif

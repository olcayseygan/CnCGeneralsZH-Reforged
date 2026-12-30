// The site's maps in the game: the folder they land in and what the map cache makes of it, the list beside it, and
// a room whose guest lacks the map, against map_site_server.h's site.  Included into test_online.cpp.

#include "Common/ArchiveFileSystem.h"
#include "Common/FileSystem.h"
#include "Common/GameState.h"
#include "Common/LocalFile.h"
#include "Common/LocalFileSystem.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RandomMapGenerator.h"
#include "Common/ThingFactory.h"
#include "Common/version.h"
#include "GameClient/GameText.h"
#include "GameClient/MapDownloads.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/SidesList.h"
#include "GameNetwork/RoomPicks.h"

namespace
{
namespace fs = std::filesystem;

class DownloadsTestFile : public LocalFile
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( DownloadsTestFile, "Win32LocalFile" )		// a pool MemoryInit.cpp has a size for
public:
	DownloadsTestFile() : LocalFile() {}
};
DownloadsTestFile::~DownloadsTestFile() {}

/// the disk, with the game's own folder, which a path without a root is in, moved to a scratch one
class DownloadsTestDisk : public LocalFileSystem
{
	fs::path m_run;

	static std::string plain( const fs::path &path )
	{
		std::string out = path.string();
		std::replace( out.begin(), out.end(), '/', '\\' );
		return out;
	}
	/// the lists are in lower case, and this disk may care
	static fs::path found( const fs::path &path )
	{
		fs::path out;
		for( const fs::path &part : path )
		{
			std::error_code problem;
			fs::path next = out / part;
			if( !out.empty() && !fs::exists( next, problem ) )
				for( fs::directory_iterator it( out, problem ), end; !problem && it != end; it.increment( problem ) )
					if( strcasecmp( it->path().filename().string().c_str(), part.string().c_str() ) == 0 )
						next = it->path();
			out = next;
		}
		return out;
	}
public:
	explicit DownloadsTestDisk( const fs::path &run ) : m_run( run ) {}
	fs::path at( const char *name ) const
	{
		std::string slashed = name;
		std::replace( slashed.begin(), slashed.end(), '\\', '/' );
		const fs::path path( slashed );
		return found( path.is_absolute() ? path : m_run / path );
	}
	void init( void ) override {}
	void reset( void ) override {}
	void update( void ) override {}
	File *openFile( const Char *name, Int access = 0 ) override
	{
		DownloadsTestFile *file = newInstance( DownloadsTestFile );
		if( file->open( at( name ).string().c_str(), access ) == FALSE )
		{
			file->close();
			return NULL;
		}
		file->deleteOnClose();
		return file;
	}
	Bool doesFileExist( const Char *name ) const override { return fs::is_regular_file( at( name ) ); }
	void getFileListInDirectory( const AsciiString &, const AsciiString &folder, const AsciiString &wanted, FilenameList &list, Bool ) const override
	{
		std::error_code problem;
		const fs::path parent = at( folder.str() );
		for( fs::recursive_directory_iterator it( parent, problem ), end; !problem && it != end; it.increment( problem ) )
			if( it->is_regular_file() && it->path().extension() == wanted.str() + 1 )
				list.insert( AsciiString( ( std::string( folder.str() ) + plain( it->path().lexically_relative( parent ) ) ).c_str() ) );
	}
	Bool getFileInfo( const AsciiString &name, FileInfo *info ) const override
	{
		std::error_code problem;
		const fs::path path = at( name.str() );
		if( !fs::is_regular_file( path, problem ) )
			return FALSE;
		const long long when = fs::last_write_time( path ).time_since_epoch().count();
		info->sizeHigh = 0;
		info->sizeLow = (Int)fs::file_size( path );
		info->timestampHigh = (Int)( when >> 32 );
		info->timestampLow = (Int)when;
		return TRUE;
	}
	Bool createDirectory( AsciiString name ) override { std::error_code problem; return fs::create_directories( at( name.str() ), problem ); }
	Bool copyFile( const Char *, const Char *, Bool ) override { return FALSE; }
	Bool deleteFile( const Char * ) override { return FALSE; }
	Bool moveFileReplacing( const Char *, const Char * ) override { return FALSE; }
	void getFilesInDirectory( const AsciiString &, const AsciiString &, std::vector<AsciiString> & ) const override {}
	AsciiString getCurrentDirectory() const override { return AsciiString::TheEmptyString; }
};

class NoArchives : public ArchiveFileSystem
{
public:
	void init( void ) override {}
	void update( void ) override {}
	void reset( void ) override {}
	void postProcessLoad( void ) override {}
	ArchiveFile *openArchiveFile( const Char * ) override { return NULL; }
	void closeArchiveFile( const Char * ) override {}
	void closeAllArchiveFiles( void ) override {}
	void closeAllFiles( void ) override {}
	Bool loadBigFilesFromDirectory( AsciiString, AsciiString, Bool, Bool ) override { return FALSE; }
};

struct LabelsOnly : public GameTextInterface
{
	AsciiStringVec none;
	void init( void ) override {}
	void reset( void ) override {}
	void update( void ) override {}
	UnicodeString fetch( const Char *label, Bool * = NULL ) override { UnicodeString text; text.translate( AsciiString( label ) ); return text; }
	UnicodeString fetch( AsciiString label, Bool *exists = NULL ) override { return fetch( label.str(), exists ); }
	AsciiStringVec &getStringsWithLabelPrefix( AsciiString ) override { return none; }
	void initMapStringFile( const AsciiString & ) override {}
};

/// what of the engine the maps need, over a run folder and a user folder with nothing in them
struct DownloadsBench
{
	AdapterRig rig;			// the memory manager
	fs::path run, user;
	GlobalData *const savedData = TheWritableGlobalData;
	Version *const savedVersion = TheVersion;
	Version version;
	LocalFileSystem *const savedDisk = TheLocalFileSystem;
	ArchiveFileSystem *const savedArchives = TheArchiveFileSystem;
	FileSystem *const savedFiles = TheFileSystem;
	GameTextInterface *const savedText = TheGameText;
	ThingFactory *const savedThings = TheThingFactory;
	GameState *const savedState = TheGameState;
	MapCache *const savedCache = TheMapCache;
	LabelsOnly labels;

	DownloadsBench()
	{
		static int made = 0;
		run = fs::temp_directory_path() / ( "test_map_downloads_" + std::to_string( std::chrono::steady_clock::now().time_since_epoch().count() ) + "_"
			+ std::to_string( ++made ) );
		fs::create_directories( run / "Maps" );
		std::ofstream( run / "Maps" / "MapCache.ini" ) << "; no maps\n";
		TheWritableGlobalData = NEW GlobalData;
		version.setVersion( 6, 0, 1, 0, "", "", "", "" );
		TheVersion = &version;
		if( TheNameKeyGenerator == NULL )		// for good: a StaticNameKey keeps the first number it was given
		{
			TheNameKeyGenerator = NEW NameKeyGenerator;
			TheNameKeyGenerator->init();
		}
		TheLocalFileSystem = NEW DownloadsTestDisk( run );
		TheArchiveFileSystem = NEW NoArchives;
		TheFileSystem = NEW FileSystem;
		TheGameText = &labels;
		TheThingFactory = NEW ThingFactory;		// a map's objects are looked up as it is read
		TheGameState = NEW GameState;
		TheMapCache = NEW MapCache;
		user = static_cast<DownloadsTestDisk *>( TheLocalFileSystem )->at( TheGlobalData->getPath_UserData().str() );
		clean();
	}
	~DownloadsBench()
	{
		MapDownloadsStop();
		clean();
		std::error_code ignored;
		fs::remove_all( run, ignored );
		delete TheMapCache;
		TheMapCache = savedCache;
		delete TheGameState;
		TheGameState = savedState;
		delete TheThingFactory;
		TheThingFactory = savedThings;
		TheGameText = savedText;
		delete TheFileSystem;
		TheFileSystem = savedFiles;
		delete TheArchiveFileSystem;
		TheArchiveFileSystem = savedArchives;
		delete TheLocalFileSystem;
		TheLocalFileSystem = savedDisk;
		delete TheWritableGlobalData;
		TheWritableGlobalData = savedData;
		TheVersion = savedVersion;
	}
	/// the scratch user folder the harness gives every test
	void clean( void )
	{
		std::error_code ignored;
		for( const char *const name : { "ReforgedMaps", "ReforgedMapsCache", "Maps" } )
			fs::remove_all( user / name, ignored );
	}
	AsciiString pathOf( const char *name ) const
	{
		AsciiString path;
		path.format( "%s\\%s\\%s.map", TheMapCache->getReforgedMapDir().str(), name, name );
		path.toLower();
		return path;
	}
	void restartCache( void )
	{
		delete TheMapCache;
		TheMapCache = NEW MapCache;
		TheMapCache->updateCache();
	}
};

/// ticks the way the menus do until done says so, for as long as a slow machine may take
template<class Done>
bool tickUntil( Done done )
{
	enum { TICKS = 4000, REST_MS = 5 };
	for( int i = 0; i < TICKS; ++i )
	{
		MapDownloadsTick();
		if( done() )
			return true;
		std::this_thread::sleep_for( std::chrono::milliseconds( REST_MS ) );
	}
	return false;
}

MapDownloadState stateOf( const AsciiString &path )
{
	const MapDownload *const map = MapDownloadOf( path );
	return map ? map->state : (MapDownloadState)-1;
}

std::vector<char> smallMap( Int seed, Int players )
{
	RandomMapSettings settings;
	settings.m_seed = seed;
	settings.m_numPlayers = players;
	settings.m_playableCells = RandomMapGenerator::cellsFor( RANDOM_MAP_SIZE_TINY, players );
	std::vector<char> bytes;
	RandomMapGenerator::generate( settings, bytes );
	return bytes;
}
}

/// a map in the folder is the Reforged list's alone, everybody in a room names it alike, and it goes with its files
TEST(a_downloaded_map_is_listed_named_and_read_again_when_it_is_another_version)
{
	enum { DUEL = 2, FOUR = 4 };
	DownloadsBench bench;
	const AsciiString path = bench.pathOf( "Test Map" );
	const fs::path file = bench.user / "ReforgedMaps" / "Test Map" / "Test Map.map";
	const auto put = [ &file ]( std::vector<char> bytes, size_t size, int minute )
	{
		bytes.resize( size );
		fs::create_directories( file.parent_path() );
		std::ofstream( file, std::ios::binary ).write( bytes.data(), bytes.size() );
		fs::last_write_time( file, fs::file_time_type( std::chrono::hours( 24 * 365 ) + std::chrono::minutes( minute ) ) );
	};
	const std::vector<char> duel = smallMap( 7, DUEL ), four = smallMap( 7, FOUR );
	const size_t size = max( duel.size(), four.size() );
	put( duel, size, 0 );
	TheMapCache->updateCache();
	CHECK( mapsOffered( MAP_FOLDER_REFORGED, DUEL ) == std::vector<AsciiString>{ path } );
	CHECK( mapsOffered( MAP_FOLDER_REFORGED, DUEL + 1 ).empty() );
	CHECK( mapsOffered( MAP_FOLDER_USER, 0 ).empty() );
	CHECK( mapsOffered( MAP_FOLDER_OFFICIAL, 0 ).empty() );
	CHECK( !isOfficialMap( path ) );
	CHECK( isReforgedMapPath( path ) && WouldMapTransfer( path ) && SidesList::isForkAIMapPath( path ) );
	const UnsignedInt before = TheMapCache->findMap( path )->m_CRC;

	// as a room, a replay and a save carry it, and back
	const AsciiString portable = TheGameState->realMapPathToPortableMapPath( path );
	CHECK_STR( portable.str(), "userdata\\reforgedmaps\\test map\\test map.map" );
	const AsciiString field = GameInfoMapField( portable );
	CHECK_STR( field.str(), "userdata/reforgedmaps/test map" );
	CHECK_STR( TheGameState->portableMapPathToRealMapPath( GameInfoMapPathFromField( field ) ).str(), path.str() );

	// the next run knows it from the cache file, and a version just as long is still another
	bench.restartCache();
	CHECK_EQ( TheMapCache->findMap( path )->m_CRC, before );
	put( four, size, 1 );
	TheMapCache->updateCache();
	CHECK_EQ( TheMapCache->findMap( path )->m_numPlayers, (Int)FOUR );
	const UnsignedInt plain = TheMapCache->findMap( path )->m_CRC;
	CHECK( plain != before );

	// its rules are as much of it as its ground: a guest with another map.ini has another map
	std::ofstream( file.parent_path() / "map.ini" ) << "GameData\nEnd\n";
	TheMapCache->updateCache();
	const UnsignedInt ruled = TheMapCache->findMap( path )->m_CRC;
	CHECK( ruled != plain );
	bench.restartCache();
	CHECK_EQ( TheMapCache->findMap( path )->m_CRC, ruled );

	fs::remove_all( file.parent_path() );
	TheMapCache->updateCache();
	CHECK( mapsOffered( MAP_FOLDER_REFORGED, 0 ).empty() );
	bench.restartCache();
	CHECK( mapsOffered( MAP_FOLDER_REFORGED, 0 ).empty() );
}

/// the site's list by what can be played and what cannot yet; without a site there is none, and with none in reach the last
TEST(the_sites_maps_are_offered_until_they_are_here)
{
	enum { DUEL = 2, CROWD = 10 };
	DownloadsBench bench;
	MapDownloadsTick();
	CHECK( MapsToDownload( 0 ).empty() && !MapDownloadsOnline() );
	MapDownloadsStop();

	TestSite server;
	CHECK( pki().ok && server.start() );
	TheWritableGlobalData->m_mapSite = server.address().c_str();
	TheWritableGlobalData->m_mapSiteKey = SITE_KEY;
	const fs::path ca = bench.run / "ca.pem";
	std::ofstream( ca ) << pki().caPem;
	TheWritableGlobalData->m_onlineCAFile = ca.string().c_str();

	const AsciiString canyon = bench.pathOf( "Canyon Fodder" ), basin = bench.pathOf( "Meltdown Basin [10]" );
	CHECK( tickUntil( [ & ] { return MapDownloadOf( canyon ) != NULL && MapDownloadOf( canyon )->picture.isNotEmpty(); } ) );
	CHECK( MapDownloadsOnline() );
	CHECK( MapsToDownload( DUEL ) == ( std::vector<AsciiString>{ canyon, basin } ) );		// the smallest first; "Old Desert" is nobody's
	CHECK( MapsToDownload( CROWD ) == std::vector<AsciiString>{ basin } );
	CHECK( MapDownloadOf( bench.pathOf( "Old Desert" ) ) == NULL );
	CHECK( MapDownloadOf( bench.pathOf( "Later" ) ) == NULL );		// it needs 7.1
	CHECK( MapDownloadOf( basin )->name == UnicodeString( u"Eriyen \u00C7anak" ) );
	CHECK( MapDownloadOf( canyon )->pictureName.startsWith( "reforged_" ) );
	CHECK( TheFileSystem->doesFileExist( MapDownloadOf( canyon )->picture.str() ) );

	const Int shelf = MapDownloadsShelf();
	MapDownloadWant( canyon );
	CHECK_EQ( stateOf( canyon ), MAP_COMING );
	CHECK( tickUntil( [ & ] { return stateOf( canyon ) != MAP_COMING; } ) );
	CHECK_EQ( stateOf( canyon ), MAP_HERE );
	CHECK( MapDownloadsShelf() != shelf );
	CHECK( fs::exists( bench.user / "ReforgedMaps" / "Canyon Fodder" / "map.ini" ) );
	CHECK( MapsToDownload( 0 ) == std::vector<AsciiString>{ basin } );

	// the next start, with the site gone: the list is the last one
	MapDownloadsStop();
	CHECK( MapDownloadOf( canyon ) == NULL );
	server.shut();
	CHECK( tickUntil( [ & ] { return MapDownloadOf( canyon ) != NULL && !MapDownloadsOnline(); } ) );
	CHECK_EQ( stateOf( canyon ), MAP_HERE );
	CHECK( MapsToDownload( 0 ) == std::vector<AsciiString>{ basin } );
	CHECK( MapDownloadOf( canyon )->picture.isNotEmpty() );
}

/// a guest without the room's map gets it from the site and says so; without the site his host sends it
TEST(a_guest_fetches_the_rooms_map)
{
	enum { HOST_IP = 1, GUEST_IP = 2, ROOMS_CRC = 1234, NEW_CRC = 1235 };
	DownloadsBench bench;
	TestSite server;
	CHECK( pki().ok && server.start() );
	TheWritableGlobalData->m_mapSite = server.address().c_str();
	TheWritableGlobalData->m_mapSiteKey = SITE_KEY;
	const fs::path ca = bench.run / "ca.pem";
	std::ofstream( ca ) << pki().caPem;
	TheWritableGlobalData->m_onlineCAFile = ca.string().c_str();

	const AsciiString canyon = bench.pathOf( "Canyon Fodder" ), basin = bench.pathOf( "Meltdown Basin [10]" );
	SkirmishGameInfo guests, hosts;
	for( SkirmishGameInfo *room : { &guests, &hosts } )
	{
		room->init();
		room->clearSlotList();
		room->setLocalIP( room == &hosts ? HOST_IP : GUEST_IP );
		room->enterGame();
		room->getSlot( 0 )->setState( SLOT_PLAYER, UnicodeString( u"Host" ), HOST_IP );
		room->getSlot( 1 )->setState( SLOT_PLAYER, UnicodeString( u"Guest" ), GUEST_IP );
		room->setMap( canyon );
		room->setMapCRC( ROOMS_CRC );
	}
	CHECK( !guests.getConstSlot( 1 )->hasMap() );
	CHECK_EQ( RoomMapPercent( &guests ), -1 );
	CHECK( RoomMapTravels( &guests ) );
	CHECK( !RoomMapIsOnSite( &guests ) );		// nobody knows yet what the site has

	// the list comes, and from then on his host need not send the map, though its download has not begun
	CHECK( tickUntil( [ & ] { return MapDownloadOf( canyon ) != NULL; } ) );
	CHECK( RoomMapIsOnSite( &guests ) );
	CHECK_EQ( RoomMapPercent( &guests ), -1 );

	// then the map, and nobody pressed anything
	Bool hasChanged = FALSE;
	CHECK( tickUntil( [ & ] { hasChanged = hasChanged || RoomFetchMap( &guests ); return RoomMapPercent( &guests ) >= 0; } ) );
	CHECK( !hasChanged );
	CHECK( tickUntil( [ & ] { return stateOf( canyon ) == MAP_HERE; } ) );
	CHECK( !RoomFetchMap( &guests ) );		// the site's file is no real map, so the cache is told of one
	MapMetaData &map = ( *TheMapCache )[ canyon ];
	map.m_CRC = ROOMS_CRC;
	CHECK( RoomFetchMap( &guests ) );
	CHECK( guests.getConstSlot( 1 )->hasMap() );
	CHECK( !RoomMapIsOnSite( &guests ) );
	CHECK( !RoomFetchMap( &guests ) );
	CHECK_EQ( RoomMapPercent( &guests ), -1 );

	// a host whose own copy became another version has the room on that one
	CHECK( !RoomFetchMap( &hosts ) );
	map.m_CRC = NEW_CRC;
	CHECK( RoomFetchMap( &hosts ) );
	CHECK_EQ( hosts.getMapCRC(), (UnsignedInt)NEW_CRC );
	CHECK( !RoomFetchMap( &hosts ) );

	// the site gone while a guest needs a map: he is left to his host, and may be ready
	server.shut();
	guests.setMap( basin );
	guests.setMapCRC( ROOMS_CRC );
	CHECK( !guests.getConstSlot( 1 )->hasMap() );
	RoomFetchMap( &guests );
	CHECK( RoomMapPercent( &guests ) >= 0 );
	CHECK( tickUntil( [ & ] { return RoomMapPercent( &guests ) < 0; } ) );
	CHECK_EQ( stateOf( basin ), MAP_FAILED );
	CHECK( !RoomMapIsOnSite( &guests ) );
	CHECK( !RoomFetchMap( &guests ) );
	CHECK_EQ( RoomMapPercent( &guests ), -1 );		// nor asked again at once
	CHECK( RoomMapTravels( &guests ) );
}

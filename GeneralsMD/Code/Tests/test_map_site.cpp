/*
 * test_map_site: the site's map list and the downloads out of it (GameNetwork/Online/MapSite).
 *
 * The signature check against RFC 8032's own vectors and one libsodium made, the names and addresses it
 * refuses, then the whole thing over TLS against a site running in this process: a list signed the way the
 * real one is (map_site_fixture.inc), maps arriving packed and not, a line cut in the middle, a file damaged
 * on the way, a list with a wrong signature, a new version, and no site at all.
 */

#include "test_harness.h"

#include "GameNetwork/Online/Ed25519Verify.h"
#include "GameNetwork/Online/MapSite.h"
#include "map_site_server.h"

#include <chrono>
#include <fstream>
#include <map>
#include <stdio.h>
#include <string>
#include <string.h>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

//-------------------------------------------------------------------------------------------------
// the signature
//-------------------------------------------------------------------------------------------------
static std::string unhex( const char *hex )
{
	std::string out;
	for (; hex[ 0 ] != 0 && hex[ 1 ] != 0; hex += 2)
	{
		unsigned byte = 0;
		sscanf( hex, "%2x", &byte );
		out += (char)byte;
	}
	return out;
}

static bool verify( const std::string &key, const std::string &message, const std::string &signature )
{
	return Ed25519Verify( (const unsigned char *)signature.data(), (const unsigned char *)message.data(), message.size(),
		(const unsigned char *)key.data() );
}

TEST(ed25519_takes_what_rfc_8032_signs_and_nothing_near_it)
{
	const char *const VECTORS[][ 3 ] = {
		{ "d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", "",
			"e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b" },
		{ "3d4017c3e843895a92b70aa74d1b7ebc9c982ccf2ec4968cc0cd55f12af4660c", "72",
			"92a009a9f0d4cab8720e820b5f642540a2b27b5416503f8fb3762223ebdb69da085ac1e43e15996e458f3613d0f11d8c387b2eaeb4302aeeb00d291612bb0c00" },
		{ "fc51cd8e6218a1a38da47ed00230f0580816ed13ba3303ac5deb911548908025", "af82",
			"6291d657deec24024827e69c3abe01a30ce548a284743a445e3680d7db5ac3ac18ff9b538d16f290ae67f760984dc6594a7c15e9716ed28dc027beceea1ec40a" },
	};
	for (int i = 0; i < 3; ++i)
	{
		const std::string key = unhex( VECTORS[ i ][ 0 ] ), message = unhex( VECTORS[ i ][ 1 ] ), signature = unhex( VECTORS[ i ][ 2 ] );
		CHECK( verify( key, message, signature ) );
		CHECK( !verify( key, message + "x", signature ) );
		int taken = 0;
		for (int bit = 0; bit < 512; bit += 7)
		{
			std::string other = signature;
			other[ bit / 8 ] ^= 1 << (bit % 8);
			taken += verify( key, message, other );
		}
		CHECK_EQ( taken, 0 );
		std::string otherKey = key;
		otherKey[ 5 ] ^= 1;
		CHECK( !verify( otherKey, message, signature ) );

		// the same second half with the order added once says the same to a sloppy check
		static const unsigned char ORDER[ 32 ] = { 0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2,
			0xde, 0xf9, 0xde, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10 };
		std::string twice = signature;
		for (int k = 0, carry = 0; k < 32; ++k)
		{
			carry += (unsigned char)twice[ 32 + k ] + ORDER[ k ];
			twice[ 32 + k ] = (char)(carry & 0xff);
			carry >>= 8;
		}
		CHECK( !verify( key, message, twice ) );
	}
}

TEST(map_site_signature_as_php_makes_it)
{
	const std::string message = "Reforged haritalar\xC4\xB1";
	const std::string key = "6kpsY+KcUgq+9VB7Ey7F+ZVHdq6+vnuSQh7qaRRG0iw=";
	const std::string signature = "qhk7NNZsMPZOcVsdxv/gtvlcujmYbuXgNCXW8eCfS/L+vgXhtzSUbrVzh77uX0hFiWwkZCsTDFiB7jHbC3Z+DA==";
	CHECK( MapSiteSigned( message, signature, key ) );
	CHECK( !MapSiteSigned( message + " ", signature, key ) );
	CHECK( !MapSiteSigned( message, signature, SITE_KEY ) );
	CHECK( !MapSiteSigned( message, "", key ) );
	CHECK( !MapSiteSigned( message, key, key ) );		// too short to be one
	CHECK( !MapSiteSigned( message, signature, "" ) );
}

//-------------------------------------------------------------------------------------------------
// names, addresses, the list
//-------------------------------------------------------------------------------------------------
TEST(map_site_takes_only_plain_names)
{
	const char *const GOOD[] = { "Canyon Fodder", "Meltdown Basin [10]", "a", "[RANK] X v2.1", "comet", "com10", "map.ini", "~x" };
	for (size_t i = 0; i < sizeof( GOOD ) / sizeof( GOOD[ 0 ] ); ++i)
		CHECK( MapSitePlainName( GOOD[ i ] ) );
	const char *const BAD[] = { "", ".", "..", ".x", " x", "x ", "x.", "a/b", "a\\b", "c:", "a*", "a?", "a\"", "a<", "a|", "a\n", "a\x7f",
		"\xC3\x87" "a", "con", "NUL.map", "Com1.x", "lpt9" };
	for (size_t i = 0; i < sizeof( BAD ) / sizeof( BAD[ 0 ] ); ++i)
		CHECK( !MapSitePlainName( BAD[ i ] ) );
	CHECK( MapSitePlainName( std::string( 128, 'x' ) ) );
	CHECK( !MapSitePlainName( std::string( 129, 'x' ) ) );
}

TEST(map_site_address)
{
	std::string host, path;
	unsigned short port = 0;
	CHECK( MapSiteAddress( "https://maps.example/api/maps/", host, port, path ) );
	CHECK( host == "maps.example" && port == 443 && path == "/api/maps" );
	CHECK( MapSiteAddress( "https://127.0.0.1:8443/m", host, port, path ) );
	CHECK( host == "127.0.0.1" && port == 8443 && path == "/m" );
	const char *const BAD[] = { "", "http://maps.example/m", "https://maps.example", "https:///m", "https://a:0/m", "https://a:70000/m",
		"https://a:1x/m", "https://a@b/m", "https://a/m m", "https://a/m\r\nX: y" };
	for (size_t i = 0; i < sizeof( BAD ) / sizeof( BAD[ 0 ] ); ++i)
		CHECK( !MapSiteAddress( BAD[ i ], host, port, path ) );
}

TEST(map_site_list_keeps_the_good_and_leaves_out_the_rest)
{
	CHECK( MapSiteSigned( FIRST_LIST, FIRST_LIST_SIGNATURE, SITE_KEY ) );
	CHECK( !MapSiteSigned( SECOND_LIST, FIRST_LIST_SIGNATURE, SITE_KEY ) );
	std::vector<MapSiteEntry> maps;
	CHECK( MapSiteParse( FIRST_LIST, maps ) );
	CHECK_EQ( maps.size(), (size_t)4 );
	if (maps.size() != 4)
		return;
	CHECK( maps[ 0 ].slug == "Canyon Fodder" && maps[ 0 ].version == "1" && maps[ 0 ].author == "Reforged" );
	CHECK( maps[ 0 ].players == 3 && maps[ 0 ].reforged && maps[ 0 ].files.size() == 3 );
	CHECK( maps[ 0 ].files[ 0 ].size == 20000 && maps[ 0 ].files[ 0 ].packed > 0 && maps[ 0 ].files[ 0 ].packed < 1000 );
	CHECK( maps[ 0 ].files[ 2 ].name == "map.ini" && maps[ 0 ].files[ 2 ].packed == 0 );
	CHECK_EQ( maps[ 0 ].travels(), maps[ 0 ].files[ 0 ].packed + maps[ 0 ].files[ 1 ].packed + maps[ 0 ].files[ 2 ].size );
	CHECK( maps[ 1 ].slug == "Meltdown Basin [10]" && maps[ 1 ].name == "Eriyen \xC3\x87" "anak" && maps[ 1 ].author.empty() );
	CHECK( maps[ 1 ].players == 10 && maps[ 1 ].files.size() == 1 );		// not the .png
	CHECK( maps[ 2 ].slug == "Old Desert" && !maps[ 2 ].reforged && maps[ 2 ].game.empty() );
	CHECK( maps[ 3 ].slug == "Later" && maps[ 3 ].game == "7.1" );

	CHECK( MapSiteParse( "{\"maps\":[]}", maps ) && maps.empty() );
	CHECK( !MapSiteParse( "{\"mods\":[]}", maps ) );
	CHECK( !MapSiteParse( "[]", maps ) );
	CHECK( !MapSiteParse( "<!DOCTYPE html>", maps ) );
	CHECK( !MapSiteParse( std::string( 5000, '[' ), maps ) );		// nesting has an end
	CHECK( !MapSiteParse( std::string( FIRST_LIST ).substr( 0, 900 ), maps ) );
}

TEST(map_site_a_map_says_which_release_it_needs)
{
	CHECK( MapSiteFits( "", "v6.0.1" ) );
	CHECK( MapSiteFits( "6.0.1", "v6.0.1" ) );
	CHECK( MapSiteFits( "6", "v6.0.0" ) );
	CHECK( MapSiteFits( "6.9.9", "v6.10.0" ) );		// numbers, not letters
	CHECK( MapSiteFits( "5.12", "v6.0.1" ) );
	CHECK( !MapSiteFits( "6.0.2", "v6.0.1" ) );
	CHECK( !MapSiteFits( "6.1", "v6.0.9" ) );
	CHECK( !MapSiteFits( "7", "v6.10.3" ) );
	CHECK( MapSiteFits( "7", "" ) );
}

//-------------------------------------------------------------------------------------------------
// the downloads
//-------------------------------------------------------------------------------------------------
struct Desk
{
	fs::path root;
	MapSite::Settings settings;

	explicit Desk( const TestSite &site )
	{
		static int made = 0;
		root = fs::temp_directory_path() / ("test_map_site_" + std::to_string( std::chrono::steady_clock::now().time_since_epoch().count() )
			+ "_" + std::to_string( ++made ));
		settings.address = site.address();
		settings.key = SITE_KEY;
		settings.caPem = pki().caPem;
		settings.maps = root / "ReforgedMaps";
		settings.kept = root / "ReforgedMapsCache";
		settings.game = "v6.0.1";		// "Later" needs 7.1
	}
	~Desk()
	{
		std::error_code ignored;
		fs::remove_all( root, ignored );
	}
};

static std::string contents( const fs::path &path )
{
	std::ifstream in( path, std::ios::binary );
	return std::string( std::istreambuf_iterator<char>( in ), std::istreambuf_iterator<char>() );
}

static void put( const fs::path &path, const std::string &bytes )
{
	fs::create_directories( path.parent_path() );
	std::ofstream( path, std::ios::binary ) << bytes;
}

template<class Done>
static bool until( Done done )
{
	for (int i = 0; i < 4000; ++i)
	{
		if (done())
			return true;
		std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
	}
	return false;
}

static MapSite::State stateOf( const MapSite &site, const char *slug )
{
	MapSite::Map map;
	return site.find( slug, map ) ? map.state : (MapSite::State)-1;
}

static bool arrives( MapSite &site, const char *slug )
{
	return until( [&] { site.settle(); const MapSite::State s = stateOf( site, slug ); return s == MapSite::HERE || s == MapSite::FAILED; } )
		&& stateOf( site, slug ) == MapSite::HERE;
}

static const char CANYON[] = "/api/maps/Canyon%20Fodder/1/Canyon%20Fodder.map.z";
static const char BASIN[] = "/api/maps/Meltdown%20Basin%20%5B10%5D/1.0/Meltdown%20Basin%20%5B10%5D.map";

TEST(map_site_downloads_a_map_whole)
{
	TestSite server;
	CHECK( pki().ok && server.start() );
	Desk desk( server );
	put( desk.settings.maps / "Old Desert" / "Old Desert.map", "old" );
	put( desk.settings.maps / "Old Desert" / "Old Desert.tga", "pic" );
	MapSite site;
	CHECK( !site.want( "Canyon Fodder" ) );		// no list yet
	CHECK( site.start( desk.settings ) );
	CHECK( until( [&] { return site.asked(); } ) );
	CHECK( site.reached() );
	CHECK_EQ( site.maps().size(), (size_t)3 );
	CHECK_EQ( stateOf( site, "Canyon Fodder" ), MapSite::ABSENT );
	CHECK_EQ( stateOf( site, "old desert" ), MapSite::HERE );

	// the pictures of the fork's maps come on their own, the maps do not
	MapSite::Map map;
	CHECK( until( [&] { return site.find( "Canyon Fodder", map ) && !map.picture.empty(); } ) );
	CHECK_EQ( contents( map.picture ).size(), (size_t)9000 );
	CHECK_EQ( server.count( CANYON ), 0 );
	CHECK( !fs::exists( desk.settings.maps / "Canyon Fodder" ) );

	const unsigned before = site.revision();
	CHECK( site.want( "canyon fodder" ) );
	CHECK( !site.want( "No Such Map" ) );
	CHECK( until( [&] { return site.find( "Canyon Fodder", map ) && map.arrived == map.entry.travels(); } ) );
	std::this_thread::sleep_for( std::chrono::milliseconds( 50 ) );
	CHECK( !fs::exists( desk.settings.maps / "Canyon Fodder" ) );		// not before the game says so
	CHECK( arrives( site, "Canyon Fodder" ) );
	CHECK( site.revision() != before );
	CHECK_EQ( contents( desk.settings.maps / "Canyon Fodder" / "Canyon Fodder.map" ).size(), (size_t)20000 );
	CHECK( contents( desk.settings.maps / "Canyon Fodder" / "map.ini" ) == "; one\r\n" );
	CHECK( site.find( "Canyon Fodder", map ) && map.picture == desk.settings.maps / "Canyon Fodder" / "Canyon Fodder.tga" );
	CHECK_EQ( server.count( "/api/maps/Canyon%20Fodder/1/Canyon%20Fodder.tga.z" ), 1 );		// the picture was not fetched twice
	CHECK( !fs::exists( desk.settings.kept / "incoming" / "Canyon Fodder" ) );
	CHECK( site.want( "Canyon Fodder" ) );
	CHECK_EQ( stateOf( site, "Canyon Fodder" ), MapSite::HERE );

	// deleted under it, and an added map.ini that would change the match
	put( desk.settings.maps / "Old Desert" / "map.ini", "x" );
	fs::remove_all( desk.settings.maps / "Canyon Fodder" );
	site.look();
	CHECK( until( [&] { return stateOf( site, "Canyon Fodder" ) == MapSite::ABSENT && stateOf( site, "Old Desert" ) == MapSite::OUTDATED; } ) );
}

TEST(map_site_survives_a_bad_line)
{
	TestSite server;
	server.cutOnce[ BASIN ] = 5000;
	server.spoilOnce[ CANYON ] = 200;
	server.hangUpAfterEach = true;		// says nothing about it, as a server that gave up on a quiet line
	server.chunked = true;
	CHECK( server.start() );
	Desk desk( server );
	MapSite site;
	CHECK( site.start( desk.settings ) );
	CHECK( until( [&] { return site.asked(); } ) );
	CHECK( site.reached() );
	site.want( "Canyon Fodder" );
	site.want( "Meltdown Basin [10]" );
	CHECK( arrives( site, "Meltdown Basin [10]" ) );
	CHECK( arrives( site, "Canyon Fodder" ) );
	CHECK_EQ( server.count( BASIN ), 2 );
	CHECK_EQ( server.count( CANYON ), 2 );
	CHECK_EQ( contents( desk.settings.maps / "Meltdown Basin [10]" / "Meltdown Basin [10].map" ).size(), (size_t)9000 );
}

TEST(map_site_refuses_what_the_key_does_not_fit)
{
	TestSite server;
	server.list( SECOND_LIST, FIRST_LIST_SIGNATURE, "\"bad\"" );
	CHECK( server.start() );
	Desk desk( server );
	{
		MapSite site;
		CHECK( site.start( desk.settings ) );
		CHECK( until( [&] { return site.asked(); } ) );
		CHECK( !site.reached() && site.maps().empty() && site.error().find( "signature" ) != std::string::npos );
	}
	{
		MapSite::Settings other = desk.settings;		// a site whose certificate another CA signed
		other.caPem = pki().otherCaPem;
		MapSite site;
		CHECK( site.start( other ) );
		CHECK( until( [&] { return site.asked(); } ) );
		CHECK( !site.reached() && site.error().find( "certificate" ) != std::string::npos );
	}
	MapSite site;
	MapSite::Settings none = desk.settings;
	none.key = "abc";
	CHECK( !site.start( none ) );
	none = desk.settings;
	none.address = "http://127.0.0.1/api/maps";
	CHECK( !site.start( none ) );
	CHECK( !fs::exists( desk.settings.kept / "maps.sig" ) );
}

TEST(map_site_new_version_and_no_site)
{
	TestSite server;
	CHECK( server.start() );
	Desk desk( server );
	{
		MapSite site;
		CHECK( site.start( desk.settings ) );
		CHECK( until( [&] { return site.want( "Canyon Fodder" ); } ) );
		CHECK( arrives( site, "Canyon Fodder" ) );
	}

	// the same list again travels as a 304, and the kept one stands
	{
		MapSite site;
		CHECK( site.start( desk.settings ) );
		CHECK( until( [&] { return site.asked(); } ) );
		CHECK( site.reached() );
		CHECK_EQ( site.maps().size(), (size_t)3 );
	}

	// only the changed file travels, and the folder changes as one
	server.list( SECOND_LIST, SECOND_LIST_SIGNATURE, "\"two\"" );
	{
		MapSite site;
		CHECK( site.start( desk.settings ) );
		CHECK( until( [&] { return site.asked(); } ) );
		CHECK_EQ( stateOf( site, "Canyon Fodder" ), MapSite::OUTDATED );
		CHECK_EQ( stateOf( site, "Old Desert" ), (MapSite::State)-1 );		// no longer listed
		site.want( "Canyon Fodder" );
		CHECK( contents( desk.settings.maps / "Canyon Fodder" / "map.ini" ) == "; one\r\n" );
		CHECK( arrives( site, "Canyon Fodder" ) );
		CHECK( contents( desk.settings.maps / "Canyon Fodder" / "map.ini" ) == "; two, longer\r\n" );
		CHECK_EQ( server.count( CANYON ), 1 );
		CHECK_EQ( server.count( "/api/maps/Canyon%20Fodder/2/Canyon%20Fodder.map.z" ), 0 );
	}

	// no site: what is here stays playable, the rest is still listed and says so when asked for
	server.shut();
	MapSite site;
	CHECK( site.start( desk.settings ) );
	CHECK( until( [&] { return site.asked(); } ) );
	CHECK( !site.reached() && !site.error().empty() );
	CHECK_EQ( site.maps().size(), (size_t)2 );
	CHECK_EQ( stateOf( site, "Canyon Fodder" ), MapSite::HERE );
	CHECK( site.want( "Meltdown Basin [10]" ) );
	CHECK( until( [&] { return stateOf( site, "Meltdown Basin [10]" ) == MapSite::FAILED; } ) );

	// a list somebody edited on this disk is not read
	site.stop();
	put( desk.settings.kept / "maps.json", std::string( SECOND_LIST ) + " " );
	CHECK( site.start( desk.settings ) );
	CHECK( until( [&] { return site.asked(); } ) );
	CHECK( site.maps().empty() );
}

/// an old game does not list it, and the updated one keeps it when there is no line
TEST(map_site_lists_a_map_from_the_release_it_needs)
{
	TestSite server;
	CHECK( server.start() );
	Desk desk( server );
	{
		MapSite site;
		CHECK( site.start( desk.settings ) );
		CHECK( until( [&] { return site.asked(); } ) );
		CHECK( site.reached() );
		CHECK_EQ( stateOf( site, "Later" ), (MapSite::State)-1 );
		CHECK( !site.want( "Later" ) );
	}
	desk.settings.game = "v7.1.0";
	{
		MapSite site;
		CHECK( site.start( desk.settings ) );
		CHECK( until( [&] { return site.want( "Later" ); } ) );
		CHECK( arrives( site, "Later" ) );
	}
	server.shut();
	MapSite site;
	CHECK( site.start( desk.settings ) );
	CHECK( until( [&] { return site.asked(); } ) );
	CHECK( !site.reached() );
	CHECK_EQ( stateOf( site, "Later" ), MapSite::HERE );
}

TEST(map_site_follows_a_version_that_moved_on)
{
	TestSite server;
	CHECK( server.start() );
	Desk desk( server );
	MapSite site;
	CHECK( site.start( desk.settings ) );
	CHECK( until( [&] { return site.asked(); } ) );
	{
		std::lock_guard<std::mutex> guard( server.lock );
		server.replies.erase( "/api/maps/Canyon%20Fodder/1/map.ini" );
	}
	server.list( SECOND_LIST, SECOND_LIST_SIGNATURE, "\"two\"" );
	site.want( "Canyon Fodder" );
	CHECK( arrives( site, "Canyon Fodder" ) );
	CHECK( contents( desk.settings.maps / "Canyon Fodder" / "map.ini" ) == "; two, longer\r\n" );
}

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

// FILE: MapSite.cpp //////////////////////////////////////////////////////////////////////////////
// Desc:   The site's map list and the downloads out of it.
///////////////////////////////////////////////////////////////////////////////////////////////////

/* In the onlineconnection library, not with the engine's precompiled header: it knows nothing of the engine,
	 and test_map_site links it alone. */

#include "GameNetwork/Online/MapSite.h"

#include "GameNetwork/Online/Ed25519Verify.h"
#include "GameNetwork/Online/OnlineConnection.h"
#include "GameNetwork/Online/OnlineTls.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <thread>

#include "mbedtls/base64.h"
#include "mbedtls/sha256.h"
#include "mbedtls/x509_crt.h"
#include "zlib.h"

namespace fs = std::filesystem;

static const size_t MAX_LIST_BYTES = 8 * 1024 * 1024;			// fifteen hundred maps are under one
static const size_t MAX_HEAD_BYTES = 16 * 1024;
static const int MAX_FILES = 16;
static const int SILENCE_TIMEOUT_MS = 15000;							// a line that says nothing this long is dead
static const int ASK_AGAIN_MS = 60 * 1000;								// the site's own Cache-Control on the list
static const int ASK_AGAIN_FAILED_MS = 5 * 1000;
static const int SETTLE_AGAIN_MS = 1000;									// after a folder that would not move
static const int TRIES = 3;																// per file, a second and then three apart

//-------------------------------------------------------------------------------------------------
// names, numbers, bytes
//-------------------------------------------------------------------------------------------------
static std::string lower( std::string s )
{
	for (size_t i = 0; i < s.size(); ++i)
		if (s[ i ] >= 'A' && s[ i ] <= 'Z')
			s[ i ] += 'a' - 'A';
	return s;
}

static std::string extensionOf( const std::string &name )
{
	const size_t dot = name.rfind( '.' );
	return dot == std::string::npos ? std::string() : lower( name.substr( dot ) );
}

/* What a map's folder may bring, and how much of it: the limits of a host's transfer (NetworkUtil.cpp's
	 transferFileRules), so that a map from here can also travel there. */
static long long sizeLimit( const std::string &extension )
{
	static const struct { const char *extension; long long bytes; } LIMITS[] = {
		{ ".map", 5 * 1024 * 1024 }, { ".ini", 2 * 1024 * 1024 }, { ".str", 512 * 1024 },
		{ ".tga", 2 * 1024 * 1024 }, { ".wak", 128 * 1024 } };
	for (size_t i = 0; i < sizeof( LIMITS ) / sizeof( LIMITS[ 0 ] ); ++i)
		if (extension == LIMITS[ i ].extension)
			return LIMITS[ i ].bytes;
	return 0;
}

bool MapSitePlainName( const std::string &name )
{
	if (name.empty() || name.size() > 128)
		return false;
	for (size_t i = 0; i < name.size(); ++i)
		if (name[ i ] < 0x20 || name[ i ] > 0x7E || strchr( "\\/:*?\"<>|", name[ i ] ) != NULL)
			return false;
	const char first = name[ 0 ], last = name[ name.size() - 1 ];
	if (first == '.' || first == ' ' || last == '.' || last == ' ')
		return false;
	// Windows opens these as a device whatever comes after the dot
	const std::string stem = lower( name.substr( 0, name.find( '.' ) ) );
	if (stem == "con" || stem == "prn" || stem == "aux" || stem == "nul")
		return false;
	return !(stem.size() == 4 && (stem.compare( 0, 3, "com" ) == 0 || stem.compare( 0, 3, "lpt" ) == 0)
		&& stem[ 3 ] >= '0' && stem[ 3 ] <= '9');
}

bool MapSiteAddress( const std::string &address, std::string &host, unsigned short &port, std::string &path )
{
	static const char SCHEME[] = "https://";
	const size_t start = sizeof( SCHEME ) - 1;
	if (address.compare( 0, start, SCHEME ) != 0)
		return false;
	for (size_t i = 0; i < address.size(); ++i)
		if (address[ i ] <= 0x20 || address[ i ] > 0x7E)
			return false;
	const size_t slash = address.find( '/', start );
	if (slash == std::string::npos)
		return false;
	std::string where = address.substr( start, slash - start );
	path = address.substr( slash );
	while (path.size() > 1 && path[ path.size() - 1 ] == '/')
		path.erase( path.size() - 1 );
	port = 443;
	const size_t colon = where.find( ':' );
	if (colon != std::string::npos)
	{
		const std::string digits = where.substr( colon + 1 );
		const int number = atoi( digits.c_str() );
		if (digits.empty() || digits.size() > 5 || digits.find_first_not_of( "0123456789" ) != std::string::npos || number < 1 || number > 65535)
			return false;
		port = (unsigned short)number;
		where.erase( colon );
	}
	host = where;
	return !host.empty() && host.find_first_of( "@?#[]" ) == std::string::npos;
}

// one segment of an address
static std::string encoded( const std::string &segment )
{
	std::string out;
	for (size_t i = 0; i < segment.size(); ++i)
	{
		const unsigned char ch = segment[ i ];
		if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || strchr( "-_.~", ch ) != NULL)
			out += (char)ch;
		else
		{
			char hex[ 4 ];
			snprintf( hex, sizeof( hex ), "%%%02X", ch );
			out += hex;
		}
	}
	return out;
}

static bool fromBase64( const std::string &text, unsigned char *out, size_t bytes )
{
	unsigned char room[ 128 ];
	size_t made = 0;
	if (mbedtls_base64_decode( room, sizeof( room ), &made, (const unsigned char *)text.data(), text.size() ) != 0 || made != bytes)
		return false;
	memcpy( out, room, bytes );
	return true;
}

static std::string sha256Of( const std::string &bytes )
{
	unsigned char hash[ 32 ];
	if (mbedtls_sha256( (const unsigned char *)bytes.data(), bytes.size(), hash, 0 ) != 0)
		return std::string();
	char hex[ 65 ];
	for (int i = 0; i < 32; ++i)
		snprintf( hex + 2 * i, 3, "%02x", hash[ i ] );
	return std::string( hex, 64 );
}

//-------------------------------------------------------------------------------------------------
// the list
//-------------------------------------------------------------------------------------------------
const MapSiteFile *MapSiteEntry::picture() const
{
	const MapSiteFile *any = NULL;
	for (size_t i = 0; i < files.size(); ++i)
		if (extensionOf( files[ i ].name ) == ".tga")
		{
			if (lower( files[ i ].name ) == lower( slug + ".tga" ))
				return &files[ i ];
			any = &files[ i ];
		}
	return any;
}

long long MapSiteEntry::travels() const
{
	long long total = 0;
	for (size_t i = 0; i < files.size(); ++i)
		total += files[ i ].packed > 0 ? files[ i ].packed : files[ i ].size;
	return total;
}

static const OnlineValue *member( const OnlineValue &object, const char *key, OnlineValue::Kind kind )
{
	for (size_t i = 0; i < object.keys.size(); ++i)
		if (object.keys[ i ] == key)
			return object.items[ i ].kind == kind ? &object.items[ i ] : NULL;
	return NULL;
}

static std::string textIn( const OnlineValue &object, const char *key )
{
	const OnlineValue *v = member( object, key, OnlineValue::STRING );
	return v == NULL ? std::string() : v->text;
}

// a count of bytes: digits alone, so no sign, no fraction and nothing that overflows
static bool sizeIn( const OnlineValue &v, long long &out )
{
	if (v.kind != OnlineValue::NUMBER || v.text.size() > 10 || v.text.find_first_not_of( "0123456789" ) != std::string::npos)
		return false;
	out = strtoll( v.text.c_str(), NULL, 10 );
	return true;
}

// [name, size, sha256] or [name, size, sha256, packed]; later items are for a later build
static bool readFile( const OnlineValue &v, MapSiteFile &out )
{
	if (v.kind != OnlineValue::ARRAY || v.items.size() < 3 || v.items[ 0 ].kind != OnlineValue::STRING || v.items[ 2 ].kind != OnlineValue::STRING)
		return false;
	out.name = v.items[ 0 ].text;
	out.sha256 = lower( v.items[ 2 ].text );
	if (!MapSitePlainName( out.name ) || !sizeIn( v.items[ 1 ], out.size )
			|| out.sha256.size() != 64 || out.sha256.find_first_not_of( "0123456789abcdef" ) != std::string::npos)
		return false;
	out.packed = 0;
	return v.items.size() < 4 || v.items[ 3 ].kind == OnlineValue::NUL || sizeIn( v.items[ 3 ], out.packed );
}

static bool readEntry( const OnlineValue &v, MapSiteEntry &out )
{
	const OnlineValue *files = member( v, "files", OnlineValue::ARRAY );
	out.slug = textIn( v, "slug" );
	out.name = textIn( v, "name" );
	out.version = textIn( v, "version" );
	out.author = textIn( v, "author" );
	out.game = textIn( v, "game" );
	if (files == NULL || files->items.size() > (size_t)MAX_FILES || !MapSitePlainName( out.slug ) || out.name.empty() || !MapSitePlainName( out.version ))
		return false;
	if (out.game.find_first_not_of( "0123456789." ) != std::string::npos)		// a later site's way to say it
		return false;
	if (const OnlineValue *players = member( v, "players", OnlineValue::NUMBER ))
		out.players = std::max( 0, std::min( atoi( players->text.c_str() ), 32 ) );
	if (const OnlineValue *reforged = member( v, "reforged", OnlineValue::BOOLEAN ))
		out.reforged = reforged->boolean;

	bool map = false;
	std::set<std::string> seen;
	for (size_t i = 0; i < files->items.size(); ++i)
	{
		MapSiteFile file;
		if (!readFile( files->items[ i ], file ))
			return false;
		const std::string extension = extensionOf( file.name );
		if (extension == ".png" || extension == ".jpg" || extension == ".jpeg")
			continue;
		// zlib adds a few bytes at worst, so the file's own limit does for the packed one
		if (file.size > sizeLimit( extension ) || file.packed > file.size + 1024 || !seen.insert( lower( file.name ) ).second)
			return false;
		map = map || lower( file.name ) == lower( out.slug + ".map" );
		out.files.push_back( file );
	}
	return map;
}

bool MapSiteFits( const std::string &needed, const std::string &game )
{
	if (needed.empty() || game.empty())
		return true;
	const char *a = needed.c_str(), *b = game.c_str();
	if (*b == 'v')
		++b;
	while (*a != 0 || *b != 0)
	{
		char *end;
		const long wants = strtol( a, &end, 10 );
		a = *end == '.' ? end + 1 : "";
		const long has = strtol( b, &end, 10 );
		b = *end == '.' ? end + 1 : "";
		if (wants != has)
			return has > wants;
	}
	return true;
}

bool MapSiteParse( const std::string &body, std::vector<MapSiteEntry> &out )
{
	out.clear();
	OnlineValue top;
	if (!OnlineParseNested( body.data(), body.size(), top ))
		return false;
	const OnlineValue *maps = member( top, "maps", OnlineValue::ARRAY );
	if (maps == NULL)
		return false;
	std::set<std::string> seen;		// one folder on Windows, whatever the case
	for (size_t i = 0; i < maps->items.size(); ++i)
	{
		MapSiteEntry entry;
		if (readEntry( maps->items[ i ], entry ) && seen.insert( lower( entry.slug ) ).second)
			out.push_back( entry );
	}
	return true;
}

bool MapSiteSigned( const std::string &body, const std::string &signature, const std::string &key )
{
	unsigned char s[ ED25519_SIGNATURE_BYTES ], k[ ED25519_KEY_BYTES ];
	return fromBase64( signature, s, sizeof( s ) ) && fromBase64( key, k, sizeof( k ) )
		&& Ed25519Verify( s, (const unsigned char *)body.data(), body.size(), k );
}

//-------------------------------------------------------------------------------------------------
// files
//-------------------------------------------------------------------------------------------------
static bool readWhole( const fs::path &path, size_t limit, std::string &out )
{
	std::error_code ignored;
	const uintmax_t size = fs::file_size( path, ignored );
	if (ignored || size > limit)
		return false;
	std::ifstream in( path, std::ios::binary );
	out.resize( (size_t)size );
	return in && (size == 0 || in.read( &out[ 0 ], (std::streamsize)size ));
}

// whole under its own name or not there
static bool writeWhole( const fs::path &path, const std::string &bytes )
{
	std::error_code problem;
	fs::create_directories( path.parent_path(), problem );
	fs::path part = path;
	part += ".part";
	{
		std::ofstream out( part, std::ios::binary | std::ios::trunc );
		out.write( bytes.data(), (std::streamsize)bytes.size() );
		out.close();
		if (!out)
		{
			fs::remove( part, problem );
			return false;
		}
	}
	fs::rename( part, path, problem );
	return !problem;
}

static bool holds( const fs::path &path, const MapSiteFile &file )
{
	std::string bytes;
	return readWhole( path, (size_t)file.size, bytes ) && bytes.size() == (size_t)file.size && sha256Of( bytes ) == file.sha256;
}

// the folder of that name in another spelling where the disk tells case apart, else the name itself
static fs::path folderOf( const fs::path &parent, const std::string &slug )
{
	std::error_code problem;
	if (!fs::exists( parent / slug, problem ))
		for (fs::directory_iterator it( parent, problem ), end; !problem && it != end; it.increment( problem ))
			if (lower( it->path().filename().u8string() ) == lower( slug ))
				return it->path();
	return parent / slug;
}

/* Exactly the list's files.  A map.ini, solo.ini or map.str beside them that the list does not name would
	 change the match, so a folder with one is another version. */
static MapSite::State stateOnDisk( const fs::path &folder, const MapSiteEntry &entry )
{
	std::error_code problem;
	if (!fs::is_directory( folder, problem ))
		return MapSite::ABSENT;
	std::set<std::string> listed;
	for (size_t i = 0; i < entry.files.size(); ++i)
	{
		if (!holds( folder / entry.files[ i ].name, entry.files[ i ] ))
			return MapSite::OUTDATED;
		listed.insert( lower( entry.files[ i ].name ) );
	}
	static const char *const READ_BY_NAME[] = { "map.ini", "solo.ini", "map.str" };
	for (int i = 0; i < 3; ++i)
		if (listed.count( READ_BY_NAME[ i ] ) == 0 && fs::exists( folder / READ_BY_NAME[ i ], problem ))
			return MapSite::OUTDATED;
	return MapSite::HERE;
}

//-------------------------------------------------------------------------------------------------
// one request after another over one connection
//-------------------------------------------------------------------------------------------------
namespace
{
	struct Answer
	{
		int status;
		std::map<std::string, std::string> head;		// names in lower case
		std::string body;

		std::string field( const char *name ) const
		{
			std::map<std::string, std::string>::const_iterator it = head.find( name );
			return it == head.end() ? std::string() : it->second;
		}
	};

	class SiteLine
	{
	public:
		SiteLine( const std::atomic<bool> &stop, const std::string &host, unsigned short port, mbedtls_x509_crt &ca )
			: m_stop( stop ), m_host( host ), m_port( port ), m_ca( ca ), m_at( 0 ) {}

		/* Empty when the site answered in full, whatever its status, else what went wrong.  A body past limit
			 is a failure.  progress is told each time how much of the body is in. */
		template<class Progress>
		std::string get( const std::string &path, const std::string &extra, size_t limit, Answer &answer, Progress progress )
		{
			for (;;)
			{
				const bool kept = m_tls != NULL;
				bool heard = false;
				const std::string why = once( path, extra, limit, answer, progress, heard );
				if (why.empty())
				{
					if (lower( answer.field( "connection" ) ) == "close")
						hangUp();
					return why;
				}
				hangUp();
				// a server closes a line it has not heard from for a while: that says nothing about this request
				if (!kept || heard || m_stop)
					return why;
			}
		}

		void hangUp() { m_tls.reset(); m_buffer.clear(); m_at = 0; }

	private:
		// more bytes behind m_buffer; empty when there are, ended set when the other end closed in good order
		std::string more( bool &ended )
		{
			ended = false;
			if (m_at > 0)
			{
				m_buffer.erase( 0, m_at );
				m_at = 0;
			}
			const long long deadline = OnlineTls::nowMS() + SILENCE_TIMEOUT_MS;
			char bytes[ 16384 ];
			while (!m_stop)
			{
				const int code = m_tls->read( bytes, sizeof( bytes ) );
				if (code > 0)
				{
					m_buffer.append( bytes, code );
					return std::string();
				}
				if (OnlineTls::isEnd( code ))
				{
					ended = true;
					return "the site closed the connection";
				}
				if (!OnlineTls::isRetry( code ))
					return "the connection broke: " + OnlineTls::describe( code );
				if (OnlineTls::nowMS() > deadline)
					return "the site stopped answering";
			}
			return "stopped";
		}

		std::string line( std::string &out )
		{
			bool ended;
			for (;;)
			{
				const size_t end = m_buffer.find( '\n', m_at );
				if (end != std::string::npos)
				{
					out = m_buffer.substr( m_at, end - m_at );
					m_at = end + 1;
					if (!out.empty() && out[ out.size() - 1 ] == '\r')
						out.erase( out.size() - 1 );
					return std::string();
				}
				if (m_buffer.size() - m_at > MAX_HEAD_BYTES)
					return "the answer is not HTTP";
				const std::string why = more( ended );
				if (!why.empty())
					return why;
			}
		}

		template<class Progress>
		std::string take( size_t count, std::string &body, Progress progress )
		{
			bool ended;
			while (count > 0)
			{
				const size_t have = std::min( count, m_buffer.size() - m_at );
				if (have == 0)
				{
					const std::string why = more( ended );
					if (!why.empty())
						return why;
					continue;
				}
				body.append( m_buffer, m_at, have );
				m_at += have;
				count -= have;
				progress( body.size() );
			}
			return std::string();
		}

		template<class Progress>
		std::string once( const std::string &path, const std::string &extra, size_t limit, Answer &answer, Progress progress, bool &heard )
		{
			answer = Answer();
			std::string why;
			if (m_tls == NULL)
			{
				m_tls.reset( new OnlineTls( m_stop ) );
				why = m_tls->open( m_host, m_port, 0, m_ca );
				if (!why.empty())
					return why;
			}

			char where[ 16 ] = "";
			if (m_port != 443)
				snprintf( where, sizeof( where ), ":%u", m_port );
			const std::string request = "GET " + path + " HTTP/1.1\r\nHost: " + m_host + where
				+ "\r\nUser-Agent: ZeroHourReforged\r\nAccept-Encoding: identity\r\n" + extra + "\r\n";
			for (size_t done = 0; done < request.size(); )
			{
				if (m_stop)
					return "stopped";
				const int code = m_tls->write( request.data() + done, request.size() - done );
				if (code > 0)
					done += code;
				else if (!OnlineTls::isRetry( code ))
					return "the connection broke while asking: " + OnlineTls::describe( code );
			}

			std::string text;
			do		// 100 and its like announce the answer, they are not it
			{
				if (!(why = line( text )).empty())
					return why;
				heard = true;
				if (text.compare( 0, 7, "HTTP/1." ) != 0 || text.size() < 12)
					return "the answer is not HTTP";
				answer.status = atoi( text.c_str() + 9 );
				answer.head.clear();
				size_t total = 0;
				for (;;)
				{
					if (!(why = line( text )).empty())
						return why;
					if (text.empty())
						break;
					const size_t colon = text.find( ':' );
					if (colon == std::string::npos || (total += text.size()) > MAX_HEAD_BYTES)
						return "the answer is not HTTP";
					const size_t from = text.find_first_not_of( " \t", colon + 1 );
					const size_t to = text.find_last_not_of( " \t" );
					answer.head[ lower( text.substr( 0, colon ) ) ] = from == std::string::npos ? std::string() : text.substr( from, to - from + 1 );
				}
			} while (answer.status >= 100 && answer.status < 200);

			if (answer.status == 204 || answer.status == 304)
				return std::string();
			if (lower( answer.field( "transfer-encoding" ) ).find( "chunked" ) != std::string::npos)
			{
				for (;;)
				{
					if (!(why = line( text )).empty())
						return why;
					char *end = NULL;
					const unsigned long count = strtoul( text.c_str(), &end, 16 );
					if (end == text.c_str() || count > limit || answer.body.size() + count > limit)
						return "the answer is too long";
					if (count == 0)
						break;
					if (!(why = take( count, answer.body, progress )).empty() || !(why = line( text )).empty())
						return why;
				}
				do
					if (!(why = line( text )).empty())
						return why;
				while (!text.empty());
				return std::string();
			}
			const std::string length = answer.field( "content-length" );
			if (!length.empty())
			{
				if (length.size() > 10 || length.find_first_not_of( "0123456789" ) != std::string::npos || strtoull( length.c_str(), NULL, 10 ) > limit)
					return "the answer is too long";
				return take( (size_t)strtoull( length.c_str(), NULL, 10 ), answer.body, progress );
			}
			// neither: the body runs until the site hangs up
			answer.head[ "connection" ] = "close";
			for (;;)
			{
				const size_t have = m_buffer.size() - m_at;
				if (answer.body.size() + have > limit)
					return "the answer is too long";
				if (!(why = take( have, answer.body, progress )).empty())
					return why;
				bool ended;
				why = more( ended );
				if (ended)
					return std::string();
				if (!why.empty())
					return why;
			}
		}

		const std::atomic<bool> &m_stop;
		const std::string m_host;
		const unsigned short m_port;
		mbedtls_x509_crt &m_ca;
		std::unique_ptr<OnlineTls> m_tls;
		std::string m_buffer;		// what arrived, read up to m_at
		size_t m_at;
	};
}

//-------------------------------------------------------------------------------------------------
// the thread
//-------------------------------------------------------------------------------------------------
struct MapSite::Impl
{
	std::thread thread;
	std::atomic<bool> stop;

	mutable std::mutex lock;				///< of everything down to the blank line
	std::condition_variable wake;
	std::vector<Map> list;
	std::deque<std::string> wanted;		///< slugs as the list has them, in the order they are fetched
	std::vector<std::string> landed;	///< whole in incoming, waiting for settle()
	unsigned revision;
	bool askNow, lookNow;
	bool asked, reached;
	std::string error;
	long long askAfter, settleAfter;		///< nowMS before which refresh() and settle() do nothing

	// set by start(), read by both
	Settings settings;
	std::string host, path;
	unsigned short port;
	mbedtls_x509_crt ca;

	// the thread's own
	std::unique_ptr<SiteLine> line;
	std::string tag;								///< the kept list's ETag, so an unchanged one is not sent again
	std::set<std::string> passed;		///< pictures that did not come; tried again with the next list

	Impl() : stop( false ), revision( 0 ), askNow( false ), lookNow( false ), asked( false ), reached( false ), askAfter( 0 ), settleAfter( 0 ), port( 0 )
	{
		mbedtls_x509_crt_init( &ca );
	}
	~Impl() { mbedtls_x509_crt_free( &ca ); }

	Map *entryOf( const std::string &slug )		// lock held
	{
		const std::string wantedName = lower( slug );
		for (size_t i = 0; i < list.size(); ++i)
			if (lower( list[ i ].entry.slug ) == wantedName)
				return &list[ i ];
		return NULL;
	}

	fs::path incoming( const std::string &slug ) const { return settings.kept / "incoming" / slug; }

	void run();
	void readKept();
	void adopt( const std::vector<MapSiteEntry> &entries );
	void look();
	void ask();
	void fetch( const std::string &slug );
	std::string fetchFile( const MapSiteEntry &entry, const MapSiteFile &file, long long before, int &status );
	bool nextPicture( MapSiteEntry &entry, MapSiteFile &file );
	void fetchPicture( const MapSiteEntry &entry, const MapSiteFile &file );
	void sweep();
	fs::path pictureOf( const MapSiteEntry &entry, State state ) const;
	void rest( int ms );
	bool read( const std::string &body, std::vector<MapSiteEntry> &entries ) const;		///< the maps this release can play
};

fs::path MapSite::Impl::pictureOf( const MapSiteEntry &entry, State state ) const
{
	const MapSiteFile *file = entry.picture();
	std::error_code problem;
	if (file == NULL)
		return fs::path();
	const fs::path kept = settings.kept / "pictures" / (file->sha256 + ".tga");
	const fs::path here = folderOf( settings.maps, entry.slug ) / file->name;
	if (state == HERE)
		return here;
	if (fs::exists( kept, problem ))
		return kept;
	return fs::exists( here, problem ) ? here : fs::path();		// the old version's beats none
}

void MapSite::Impl::rest( int ms )
{
	std::unique_lock<std::mutex> guard( lock );
	wake.wait_for( guard, std::chrono::milliseconds( ms ), [this] { return stop.load(); } );
}

bool MapSite::Impl::read( const std::string &body, std::vector<MapSiteEntry> &entries ) const
{
	if (!MapSiteParse( body, entries ))
		return false;
	const std::string &game = settings.game;
	entries.erase( std::remove_if( entries.begin(), entries.end(), [ &game ]( const MapSiteEntry &entry )
	{
		return !MapSiteFits( entry.game, game );
	} ), entries.end() );
	return true;
}

void MapSite::Impl::readKept()
{
	std::string body, note;
	if (!readWhole( settings.kept / "maps.json", MAX_LIST_BYTES, body ) || !readWhole( settings.kept / "maps.sig", 1024, note ))
		return;
	const size_t end = note.find( '\n' );
	std::vector<MapSiteEntry> entries;
	if (end == std::string::npos || !MapSiteSigned( body, note.substr( 0, end ), settings.key ) || !read( body, entries ))
		return;
	tag = note.substr( end + 1 );
	adopt( entries );
}

// what the list says now, against what is on the disk; a download under way for a version still listed goes on
void MapSite::Impl::adopt( const std::vector<MapSiteEntry> &entries )
{
	std::vector<Map> next( entries.size() );
	for (size_t i = 0; i < entries.size(); ++i)
	{
		next[ i ].entry = entries[ i ];
		next[ i ].arrived = 0;
		next[ i ].state = stateOnDisk( folderOf( settings.maps, entries[ i ].slug ), entries[ i ] );
		next[ i ].picture = pictureOf( entries[ i ], next[ i ].state );
	}
	std::lock_guard<std::mutex> guard( lock );
	for (size_t i = 0; i < next.size(); ++i)
	{
		const Map *before = entryOf( next[ i ].entry.slug );
		if (before != NULL && next[ i ].state != HERE && (before->state == WAITING || before->state == COMING || before->state == FAILED))
		{
			next[ i ].state = before->state;
			next[ i ].arrived = before->arrived;
		}
	}
	list.swap( next );
	for (size_t i = wanted.size(); i-- > 0; )
	{
		const Map *map = entryOf( wanted[ i ] );
		if (map == NULL || map->state == HERE)
			wanted.erase( wanted.begin() + i );
	}
	++revision;
}

void MapSite::Impl::look()
{
	std::vector<MapSiteEntry> entries;
	{
		std::lock_guard<std::mutex> guard( lock );
		for (size_t i = 0; i < list.size(); ++i)
			entries.push_back( list[ i ].entry );
	}
	adopt( entries );
}

void MapSite::Impl::ask()
{
	Answer answer;
	std::string why = line->get( path, tag.empty() ? tag : "If-None-Match: " + tag + "\r\n", MAX_LIST_BYTES, answer, []( size_t ) {} );
	std::vector<MapSiteEntry> entries;
	if (why.empty() && answer.status != 304)
	{
		char status[ 64 ];
		snprintf( status, sizeof( status ), "the site answered %d", answer.status );
		const std::string signature = answer.field( "x-signature" );
		if (answer.status != 200)
			why = status;
		else if (!MapSiteSigned( answer.body, signature, settings.key ))
			why = "the list's signature does not fit the key";
		else if (!read( answer.body, entries ))
			why = "the list does not read";
		else
		{
			// the signature last: a list without the one that fits it is not read back
			tag = answer.field( "etag" );
			std::error_code problem;
			fs::remove( settings.kept / "maps.sig", problem );
			if (writeWhole( settings.kept / "maps.json", answer.body ))
				writeWhole( settings.kept / "maps.sig", signature + "\n" + tag );
			passed.clear();
			adopt( entries );
			sweep();
		}
	}
	std::lock_guard<std::mutex> guard( lock );
	if (stop)
		return;
	asked = true;
	reached = why.empty();
	error = why;
	askAfter = OnlineTls::nowMS() + (reached ? ASK_AGAIN_MS : ASK_AGAIN_FAILED_MS);
	++revision;
}

// pictures and half downloads of maps the list no longer has
void MapSite::Impl::sweep()
{
	std::set<std::string> pictures, folders;
	{
		std::lock_guard<std::mutex> guard( lock );
		for (size_t i = 0; i < list.size(); ++i)
		{
			if (const MapSiteFile *file = list[ i ].entry.picture())
				pictures.insert( file->sha256 + ".tga" );
			folders.insert( lower( list[ i ].entry.slug ) );
		}
	}
	const fs::path parents[ 2 ] = { settings.kept / "pictures", settings.kept / "incoming" };
	for (int i = 0; i < 2; ++i)
	{
		std::error_code problem;
		std::vector<fs::path> gone;
		for (fs::directory_iterator it( parents[ i ], problem ), end; !problem && it != end; it.increment( problem ))
			if ((i == 0 ? pictures : folders).count( lower( it->path().filename().u8string() ) ) == 0)
				gone.push_back( it->path() );
		for (size_t k = 0; k < gone.size(); ++k)
			fs::remove_all( gone[ k ], problem );
	}
}

/* One file, checked, into incoming.  Empty when it is there, else why not; status is the site's, 0 when it
	 did not answer.  before: the bytes of the map's files that came ahead of this one. */
std::string MapSite::Impl::fetchFile( const MapSiteEntry &entry, const MapSiteFile &file, long long before, int &status )
{
	status = 0;
	const std::string address = path + "/" + encoded( entry.slug ) + "/" + encoded( entry.version ) + "/" + encoded( file.name )
		+ (file.packed > 0 ? ".z" : "");
	const size_t travels = (size_t)(file.packed > 0 ? file.packed : file.size);
	const long long step = std::max( 1LL, entry.travels() / 100 );		// a new revision a percent, not one a packet
	Answer answer;
	std::string why = line->get( address, std::string(), travels, answer, [&]( size_t have )
	{
		std::lock_guard<std::mutex> guard( lock );
		Map *map = entryOf( entry.slug );
		if (map != NULL && map->state == COMING && ((long long)have == (long long)travels || before + (long long)have >= map->arrived + step))
		{
			map->arrived = before + (long long)have;
			++revision;
		}
	} );
	if (!why.empty())
		return why;
	status = answer.status;
	if (status != 200)
	{
		char text[ 64 ];
		snprintf( text, sizeof( text ), " answered %d", status );
		return address + text;
	}
	std::string bytes;
	if (file.packed > 0)
	{
		bytes.resize( (size_t)file.size + 1 );		// one more, so a longer file is not taken for a whole one
		uLongf made = (uLongf)bytes.size();
		if (uncompress( (Bytef *)&bytes[ 0 ], &made, (const Bytef *)answer.body.data(), (uLong)answer.body.size() ) != Z_OK)
			return file.name + " does not unpack";
		bytes.resize( made );
	}
	else
		bytes.swap( answer.body );
	if ((long long)bytes.size() != file.size || sha256Of( bytes ) != file.sha256)
		return file.name + " is not the file the list names";
	if (!writeWhole( incoming( entry.slug ) / file.name, bytes ))
		return "could not write " + file.name;
	return std::string();
}

void MapSite::Impl::fetch( const std::string &slug )
{
	std::string why;
	bool askedAgain = false;
	for (;;)
	{
		MapSiteEntry entry;
		{
			std::lock_guard<std::mutex> guard( lock );
			Map *map = entryOf( slug );
			if (map == NULL || map->state == HERE)
				return;
			map->state = COMING;
			map->arrived = 0;
			entry = map->entry;
			++revision;
		}

		// only the list's files, so nothing from another version comes along
		std::error_code problem;
		std::set<std::string> names;
		for (size_t i = 0; i < entry.files.size(); ++i)
			names.insert( entry.files[ i ].name );
		std::vector<fs::path> strays;
		for (fs::directory_iterator it( incoming( entry.slug ), problem ), end; !problem && it != end; it.increment( problem ))
			if (names.count( it->path().filename().u8string() ) == 0)
				strays.push_back( it->path() );
		for (size_t i = 0; i < strays.size(); ++i)
			fs::remove_all( strays[ i ], problem );

		why.clear();
		int status = 0;
		long long before = 0;
		const fs::path here = folderOf( settings.maps, entry.slug );
		for (size_t i = 0; i < entry.files.size() && why.empty() && !stop; ++i)
		{
			const MapSiteFile &file = entry.files[ i ];
			std::string bytes;
			// from the last try, or the same in the version that is here
			if (!holds( incoming( entry.slug ) / file.name, file )
					&& !(holds( here / file.name, file ) && readWhole( here / file.name, (size_t)file.size, bytes )
						&& writeWhole( incoming( entry.slug ) / file.name, bytes )))
				for (int attempt = 1; ; ++attempt)
				{
					why = fetchFile( entry, file, before, status );
					// a refusal stays one; a broken line or a file damaged on the way may not
					if (why.empty() || stop || attempt == TRIES || (status >= 400 && status < 500))
						break;
					rest( attempt == 1 ? 1000 : 3000 );
				}
			before += file.packed > 0 ? file.packed : file.size;
		}
		if (stop)
			return;
		if (status == 404 && !askedAgain)		// the map moved to a new version since the list was read
		{
			askedAgain = true;
			ask();
			continue;
		}

		std::lock_guard<std::mutex> guard( lock );
		Map *map = entryOf( slug );
		if (map != NULL)
		{
			if (why.empty())
			{
				map->arrived = entry.travels();
				landed.push_back( entry.slug );
			}
			else
				map->state = FAILED;
		}
		if (!why.empty())
			error = why;
		++revision;
		return;
	}
}

// the fork's own maps, whose cards the game draws before they are downloaded
bool MapSite::Impl::nextPicture( MapSiteEntry &entry, MapSiteFile &file )
{
	std::lock_guard<std::mutex> guard( lock );
	if (!reached)
		return false;
	for (size_t i = 0; i < list.size(); ++i)
	{
		const MapSiteFile *picture = list[ i ].entry.reforged && list[ i ].state != HERE ? list[ i ].entry.picture() : NULL;
		std::error_code problem;
		if (picture != NULL && passed.count( picture->sha256 ) == 0
				&& !fs::exists( settings.kept / "pictures" / (picture->sha256 + ".tga"), problem ))
		{
			entry = list[ i ].entry;
			file = *picture;
			return true;
		}
	}
	return false;
}

void MapSite::Impl::fetchPicture( const MapSiteEntry &entry, const MapSiteFile &file )
{
	int status = 0;
	const fs::path arrived = incoming( entry.slug ) / file.name;		// the download finds it there and does not fetch it again
	const fs::path kept = settings.kept / "pictures" / (file.sha256 + ".tga");
	std::string bytes;
	if ((!holds( arrived, file ) && !fetchFile( entry, file, 0, status ).empty())
			|| !readWhole( arrived, (size_t)file.size, bytes ) || !writeWhole( kept, bytes ))
	{
		passed.insert( file.sha256 );
		return;
	}
	std::lock_guard<std::mutex> guard( lock );
	if (Map *map = entryOf( entry.slug ))
	{
		map->picture = kept;
		++revision;
	}
}

void MapSite::Impl::run()
{
	line.reset( new SiteLine( stop, host, port, ca ) );
	readKept();
	ask();
	while (!stop)
	{
		std::string slug;
		bool asking = false, looking = false;
		{
			std::lock_guard<std::mutex> guard( lock );
			if (askNow)
				asking = true;
			else if (lookNow)
				looking = true;
			else if (!wanted.empty())
			{
				slug = wanted.front();
				wanted.pop_front();
			}
			askNow = askNow && !asking;
			lookNow = lookNow && !looking;
		}
		MapSiteEntry entry;
		MapSiteFile file;
		if (asking)
			ask();
		else if (looking)
			look();
		else if (!slug.empty())
			fetch( slug );
		else if (nextPicture( entry, file ))
			fetchPicture( entry, file );
		else
		{
			line->hangUp();		// nothing to do for now, so no line held open
			std::unique_lock<std::mutex> guard( lock );
			wake.wait( guard, [this] { return stop || askNow || lookNow || !wanted.empty(); } );
		}
	}
	line.reset();
}

//-------------------------------------------------------------------------------------------------
// the game's side
//-------------------------------------------------------------------------------------------------
MapSite::MapSite() : m_impl( new Impl )
{
}

MapSite::~MapSite()
{
	stop();
	delete m_impl;
}

bool MapSite::start( const Settings &settings )
{
	stop();
	Impl &my = *m_impl;
	unsigned char key[ ED25519_KEY_BYTES ];
	if (!MapSiteAddress( settings.address, my.host, my.port, my.path ) || !fromBase64( settings.key, key, sizeof( key ) ))
		return false;
	// mbedtls_x509_crt_parse wants a PEM's terminating NUL counted in the length
	const std::string pem = settings.caPem.empty() ? std::string( OnlineConnection::defaultRoots() ) : settings.caPem;
	mbedtls_x509_crt_free( &my.ca );
	mbedtls_x509_crt_init( &my.ca );
	if (mbedtls_x509_crt_parse( &my.ca, (const unsigned char *)pem.c_str(), pem.size() + 1 ) < 0 || my.ca.raw.len == 0)
		return false;

	my.settings = settings;
	my.list.clear();
	my.wanted.clear();
	my.landed.clear();
	my.passed.clear();
	my.tag.clear();
	my.error.clear();
	my.askNow = my.lookNow = my.asked = my.reached = false;
	my.askAfter = my.settleAfter = 0;
	++my.revision;
	my.stop = false;
	my.thread = std::thread( &Impl::run, m_impl );
	return true;
}

void MapSite::stop()
{
	if (!m_impl->thread.joinable())
		return;
	{
		std::lock_guard<std::mutex> guard( m_impl->lock );
		m_impl->stop = true;
	}
	m_impl->wake.notify_all();
	m_impl->thread.join();
}

void MapSite::refresh()
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	if (!m_impl->asked || OnlineTls::nowMS() < m_impl->askAfter)
		return;
	m_impl->askNow = true;
	m_impl->wake.notify_all();
}

void MapSite::look()
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	m_impl->lookNow = true;
	m_impl->wake.notify_all();
}

bool MapSite::want( const std::string &slug )
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	Map *map = m_impl->entryOf( slug );
	if (map == NULL)
		return false;
	if (map->state == HERE || map->state == COMING)
		return true;
	const std::string name = map->entry.slug;
	std::deque<std::string> &wanted = m_impl->wanted;
	wanted.erase( std::remove( wanted.begin(), wanted.end(), name ), wanted.end() );
	wanted.push_front( name );
	if (map->state != WAITING)
	{
		map->state = WAITING;
		map->arrived = 0;
		++m_impl->revision;
	}
	m_impl->wake.notify_all();
	return true;
}

int MapSite::settle()
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	int settled = 0;
	if (m_impl->landed.empty() || OnlineTls::nowMS() < m_impl->settleAfter)
		return 0;
	for (size_t i = 0; i < m_impl->landed.size(); )
	{
		const std::string slug = m_impl->landed[ i ];
		const fs::path &maps = m_impl->settings.maps;
		const fs::path from = m_impl->incoming( slug ), old = m_impl->settings.kept / "replaced";
		const fs::path before = folderOf( maps, slug );
		std::error_code problem, ignored;
		fs::create_directories( maps, ignored );
		fs::remove_all( old, ignored );
		const bool replaces = fs::exists( before, ignored );
		if (replaces)
			fs::rename( before, old, problem );
		if (!problem)
		{
			fs::rename( from, maps / slug, problem );
			if (problem && replaces)
				fs::rename( old, before, ignored );
		}
		if (problem)		// something has a file in it open
		{
			m_impl->settleAfter = OnlineTls::nowMS() + SETTLE_AGAIN_MS;
			++i;
			continue;
		}
		fs::remove_all( old, ignored );
		m_impl->landed.erase( m_impl->landed.begin() + i );
		if (Map *map = m_impl->entryOf( slug ))
		{
			map->state = HERE;
			map->picture = m_impl->pictureOf( map->entry, HERE );
		}
		++m_impl->revision;
		++settled;
	}
	if (settled > 0)		// the list may have moved on to another version since these were fetched
	{
		m_impl->lookNow = true;
		m_impl->wake.notify_all();
	}
	return settled;
}

std::vector<MapSite::Map> MapSite::maps() const
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	return m_impl->list;
}

bool MapSite::find( const std::string &slug, Map &out ) const
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	const Map *map = m_impl->entryOf( slug );
	if (map == NULL)
		return false;
	out = *map;
	return true;
}

unsigned MapSite::revision() const
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	return m_impl->revision;
}

bool MapSite::asked() const
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	return m_impl->asked;
}

bool MapSite::reached() const
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	return m_impl->reached;
}

std::string MapSite::error() const
{
	std::lock_guard<std::mutex> guard( m_impl->lock );
	return m_impl->error;
}

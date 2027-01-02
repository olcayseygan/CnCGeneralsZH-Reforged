/*
**	Copyright 2026 İlyas Akın
**	Additional terms under GNU GPL section 7 apply: see LICENSE.md.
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

/*
 * The build fingerprint (N1, decision 5): one 32-bit value over the content of the tracked files under
 * GeneralsMD/Code that can reach the game (Tests/ and the stand-alone Tools/ programs are left out), which GlobalData.cpp folds into m_exeCRC in place of the executable's own bytes,
 * so that two builds of the same source agree whatever compiled them.
 *
 * "Tracked" is the committed list GeneralsMD/Code/BuildFingerprint.manifest: paths relative to
 * GeneralsMD/Code, '/' separators, sorted bytewise.  It needs no git at build time (a release tarball has
 * none); Tools/fingerprint-manifest.sh writes it from `git ls-files`, and ctest's
 * build_fingerprint_manifest checks it still matches wherever git is at hand.
 *
 * The value: CRC-32 (IEEE 802.3, reflected polynomial 0xEDB88320, initial and final XOR 0xFFFFFFFF, as
 * zlib's crc32) over, for each listed file in order, its path, a NUL, its content with every run of CRs
 * directly before an LF removed (a Windows checkout with autocrlf and a Mac one then agree, however the
 * conversion added CRs), and a NUL.  A missing listed file is an
 * error: that is not the same source.
 *
 * Only what changed is read again.  The listed files are some 400 MB, nearly all of it Data/, and an edit
 * to one source used to mean reading every one of them.  A CRC over a concatenation follows from the CRCs
 * of its pieces and their lengths (zlib's crc32_combine), so the header mode keeps each file's own CRC and
 * length in <header>.cache, under the file's size and modification time, and hashes again only a file
 * whose size or time differs.  The value is the same one, bit for bit, as reading everything.  The cache
 * is the build folder's own: nothing of it is committed and a fresh build folder reads everything.
 * A file changed within the last few seconds is not cached, so an edit in the same clock tick as the run
 * is seen next time (git's "racily clean" rule).  What it cannot see: a file rewritten with other content
 * but the same size and time (cp -p, rsync -a, an unpacked archive); ninja's own test of whether to run
 * this at all misses such a file already.  Delete the cache, or the build folder, after one.
 * --print never reads or writes a cache, so ctest's build_fingerprint_check compares the header against
 * a full read.
 *
 *   build_fingerprint <GeneralsMD/Code> <manifest> <header>   write the header if its value changed
 *   build_fingerprint --print <GeneralsMD/Code> <manifest>    print the value and the file count
 */

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <chrono>
#include <filesystem>
#include <string>
#include <system_error>
#include <unordered_map>
#include <vector>

namespace {

namespace fs = std::filesystem;

uint32_t table[ 256 ];

void makeTable()
{
	for (uint32_t i = 0; i < 256; ++i)
	{
		uint32_t c = i;
		for (int k = 0; k < 8; ++k)
			c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
		table[i] = c;
	}
}

uint32_t update( uint32_t crc, const unsigned char *p, size_t n )
{
	for (size_t i = 0; i < n; ++i)
		crc = table[(crc ^ p[i]) & 0xFF] ^ (crc >> 8);
	return crc;
}

/// a * b modulo the CRC polynomial, both reflected as the CRC holds them (zlib's multmodp)
uint32_t multModP( uint32_t a, uint32_t b )
{
	uint32_t m = 1u << 31, p = 0;
	for (;;)
	{
		if (a & m)
		{
			p ^= b;
			if ((a & (m - 1)) == 0)
				break;
		}
		m >>= 1;
		b = (b & 1) ? (b >> 1) ^ 0xEDB88320u : b >> 1;
	}
	return p;
}

/// The CRC of A followed by B, from the CRC of each and B's length in bytes (zlib's crc32_combine).  Both
/// CRCs are final values, with the initial and final XOR applied; the CRC of nothing is 0.
uint32_t combine( uint32_t crcA, uint32_t crcB, uint64_t lengthB )
{
	// x^(8 * lengthB) modulo P: square-and-multiply over x^(2^k), starting at x^8 for one byte
	uint32_t power = 1u << 31;		// x^0
	uint32_t square = 1u << 23;		// x^8
	for (uint64_t n = lengthB; n != 0; n >>= 1)
	{
		if (n & 1)
			power = multModP( square, power );
		square = multModP( square, square );
	}
	return multModP( power, crcA ) ^ crcB;
}

bool readFile( const std::string &path, std::vector<unsigned char> &bytes )
{
	FILE *f = fopen( path.c_str(), "rb" );
	if (f == NULL)
		return false;
	bytes.clear();
	unsigned char buffer[ 65536 ];
	size_t got;
	while ((got = fread( buffer, 1, sizeof( buffer ), f )) > 0)
		bytes.insert( bytes.end(), buffer, buffer + got );
	fclose( f );
	return true;
}

/// One listed file's part of the stream: its CRC on its own, how many bytes it is, and what it was taken from
struct Piece
{
	long long time;			// modification time, in the file clock's own ticks
	unsigned long long size;	// on disk, before the CRs go
	uint32_t crc;
	unsigned long long length;	// the path, a NUL, the normalised content, a NUL
};

typedef std::unordered_map<std::string, Piece> Cache;

const char CACHE_TAG[] = "build_fingerprint cache 1";

/// The cache a run left for this root, or nothing: a cache that does not read back whole is not used at all
Cache loadCache( const std::string &path, const std::string &root )
{
	Cache cache;
	std::vector<unsigned char> bytes;
	if (!readFile( path, bytes ))
		return cache;
	const std::string text( bytes.begin(), bytes.end() );
	size_t at = text.find( '\n' );
	if (at == std::string::npos || text.compare( 0, at, std::string( CACHE_TAG ) + " " + root ) != 0)
		return cache;
	for (++at; at < text.size(); )
	{
		const size_t end = text.find( '\n', at );
		if (end == std::string::npos)
			return Cache();
		Piece piece;
		unsigned crc;
		int used = 0;
		const std::string line = text.substr( at, end - at );
		if (sscanf( line.c_str(), "%lld %llu %x %llu %n", &piece.time, &piece.size, &crc, &piece.length, &used ) != 4
			|| used <= 0 || (size_t)used >= line.size())
			return Cache();
		piece.crc = crc;
		cache[ line.substr( used ) ] = piece;
		at = end + 1;
	}
	return cache;
}

/// Written next to the header and renamed over the old one, so a run cut short leaves the old cache or none
void saveCache( const std::string &path, const std::string &root, const std::vector<std::pair<std::string, Piece> > &pieces )
{
	const std::string temp = path + ".tmp";
	FILE *f = fopen( temp.c_str(), "wb" );
	bool ok = f != NULL && fprintf( f, "%s %s\n", CACHE_TAG, root.c_str() ) > 0;
	for (size_t i = 0; ok && i < pieces.size(); ++i)
	{
		const Piece &p = pieces[i].second;
		ok = fprintf( f, "%lld %llu %08x %llu %s\n", p.time, p.size, (unsigned)p.crc, p.length, pieces[i].first.c_str() ) > 0;
	}
	if (f != NULL && fclose( f ) != 0)
		ok = false;
	std::error_code error;
	if (ok)
		fs::rename( temp, path, error );
	if (!ok || error)
	{
		fs::remove( temp, error );
		fs::remove( path, error );		// a stale cache is worse than none
		fprintf( stderr, "build_fingerprint: cannot write %s; the next run reads every file\n", path.c_str() );
	}
}

/// The fingerprint; FALSE with `error` for a missing file or an unreadable manifest.  With `cachePath`,
/// the pieces of unchanged files come from the cache there, and the cache is written again.
bool fingerprint( const std::string &root, const std::string &manifest, const char *cachePath,
	uint32_t &value, unsigned &files, unsigned &read, std::string &error )
{
	std::vector<unsigned char> list;
	if (!readFile( manifest, list ))
	{
		error = "cannot read " + manifest;
		return false;
	}
	makeTable();
	Cache cache;
	if (cachePath != NULL)
		cache = loadCache( cachePath, root );
	// A time this close to now may yet be shared by an edit that follows in the same tick
	const fs::file_time_type fresh = fs::file_time_type::clock::now() - std::chrono::seconds( 3 );
	std::vector<std::pair<std::string, Piece> > keep;
	uint32_t crc = 0;		// the CRC of nothing
	files = 0;
	read = 0;
	std::string line;
	std::vector<unsigned char> content, normal;
	for (size_t i = 0; i <= list.size(); ++i)
	{
		if (i < list.size() && list[i] != '\n')
		{
			if (list[i] != '\r')
				line += (char)list[i];
			continue;
		}
		if (line.empty())
			continue;
		const std::string path = root + "/" + line;
		Piece piece = Piece();
		bool known = false;
		fs::file_time_type time = fs::file_time_type();
		if (cachePath != NULL)
		{
			std::error_code statError;
			time = fs::last_write_time( path, statError );
			const uintmax_t size = statError ? 0 : fs::file_size( path, statError );
			if (statError)
			{
				error = "a listed file is missing: " + line;
				return false;
			}
			piece.time = (long long)time.time_since_epoch().count();
			piece.size = size;
			Cache::const_iterator found = cache.find( line );
			known = found != cache.end() && found->second.time == piece.time && found->second.size == piece.size;
			if (known)
				piece = found->second;
		}
		if (!known)
		{
			if (!readFile( path, content ))
			{
				error = "a listed file is missing: " + line;
				return false;
			}
			// Every run of CRs directly before an LF goes: idempotent, so it absorbs however a checkout's
			// conversion added CRs (the tree holds some \r\r\n, which one pass of CRLF-to-LF would leave as CRLF)
			normal.clear();
			for (size_t k = 0; k < content.size(); ++k)
			{
				if (content[k] == '\r')
				{
					size_t run = k;
					while (run < content.size() && content[run] == '\r')
						++run;
					if (run < content.size() && content[run] == '\n')
					{
						k = run - 1;		// drop the CRs; the LF comes next
						continue;
					}
				}
				normal.push_back( content[k] );
			}
			static const unsigned char nul = 0;
			uint32_t own = 0xFFFFFFFFu;
			own = update( own, (const unsigned char *)line.data(), line.size() );
			own = update( own, &nul, 1 );
			own = update( own, normal.data(), normal.size() );
			own = update( own, &nul, 1 );
			piece.crc = own ^ 0xFFFFFFFFu;
			piece.length = line.size() + 1 + normal.size() + 1;
			++read;
		}
		crc = combine( crc, piece.crc, piece.length );
		// A piece read here is kept only if its time is old enough to trust and its size is what it was
		// before the read (a file that changed while it was read is read again next time)
		if (cachePath != NULL && (known || (time < fresh && content.size() == piece.size)))
			keep.push_back( std::make_pair( line, piece ) );
		++files;
		line.clear();
	}
	value = crc;
	if (cachePath != NULL)
		saveCache( cachePath, root, keep );
	return true;
}

}	// namespace

int main( int argc, char **argv )
{
	const bool print = argc == 4 && strcmp( argv[1], "--print" ) == 0;
	if (!print && argc != 4)
	{
		fprintf( stderr, "usage: build_fingerprint <GeneralsMD/Code> <manifest> <header>\n"
			"       build_fingerprint --print <GeneralsMD/Code> <manifest>\n" );
		return 2;
	}
	uint32_t value;
	unsigned files, read;
	std::string error;
	const std::string cache = print ? std::string() : std::string( argv[3] ) + ".cache";
	if (!fingerprint( argv[print ? 2 : 1], argv[print ? 3 : 2], print ? NULL : cache.c_str(), value, files, read, error ))
	{
		fprintf( stderr, "build_fingerprint: %s\n", error.c_str() );
		return 1;
	}
	if (print)
	{
		printf( "0x%08X %u\n", value, files );
		return 0;
	}
	char header[ 512 ];
	snprintf( header, sizeof( header ),
		"// Generated by Tools/fingerprint/build_fingerprint.cpp at build time: do not edit.\n"
		"// CRC-32 over the %u files BuildFingerprint.manifest lists (N1, decision 5).\n"
		"#pragma once\n"
		"#define ZH_BUILD_FINGERPRINT 0x%08Xu\n"
		"#define ZH_BUILD_FINGERPRINT_FILES %uu\n", files, value, files );
	// Written only when it changed, so an unchanged value recompiles nothing
	std::vector<unsigned char> old;
	if (readFile( argv[3], old ) && std::string( old.begin(), old.end() ) == header)
		return 0;
	FILE *f = fopen( argv[3], "wb" );
	if (f == NULL || fputs( header, f ) < 0 || fclose( f ) != 0)
	{
		fprintf( stderr, "build_fingerprint: cannot write %s\n", argv[3] );
		return 1;
	}
	return 0;
}

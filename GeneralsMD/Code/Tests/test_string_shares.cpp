/*
**	Copyright 2026 Ibrahim Alzaidi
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

/* More live strings sharing one buffer than its 16-bit reference count holds.

	 AsciiString's and UnicodeString's counts are 16 bits.  In a skirmish of 9 December 2026 every live
	 particle system held a copy of its template's particle name, and one name's buffer had more than
	 65,535 of them: the copy that made 65,536 wrapped the count to 0.  The copy after that set it to 1
	 with 65,537 strings on the buffer, so the next release freed the buffer under all of them, and every
	 holder after that decremented, and freed, whatever the allocator had put there since.  The game
	 crashed frames later, when the walk of the particle systems' list read eight letters of a model's
	 sub-object name where a ParticleSystem pointer should have been.

	 The real strings and memory manager.  The count stops at AsciiString::MAX_SHARES and a copy that
	 finds it there takes a buffer of its own, so: every copy reads the text, the first string still
	 reads it after the allocator has handed blocks out and every copy but it has gone, and the copies
	 that went past the limit are strings of their own, not a count nobody can trust. */

#include "PreRTS.h"

#include "Common/AsciiString.h"
#include "Common/CriticalSection.h"
#include "Common/ExecutableDirectory.h"
#include "Common/GameMemory.h"
#include "Common/JobSystem.h"
#include "Common/UnicodeString.h"
#include "Lib/WideCharFns.h"

#include <stdio.h>
#include <string.h>
#include <vector>

static int s_failed = 0;
#define CHECK( x ) do { if (!(x)) { printf( "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x ); ++s_failed; } } while (0)

/* 4,464 past what the count holds, as the match was some thousands past it when its wave died. */
static const Int COPIES = 70000;
/* how many are still alive when the allocator is asked for other blocks of the same size */
static const Int KEPT = 20000;

static void asciiShares( void )
{
	const char *const text = "EXSmokePuff.tga";		// SmolderingSmoke's particle: 20 bytes with its header, so a 32-byte block, as a std::list node is
	AsciiString first = text;
	std::vector<AsciiString> copies;
	copies.reserve( COPIES );
	for (Int i = 0; i < COPIES; ++i)
		copies.push_back( first );

	Int wrong = 0;
	for (Int i = 0; i < COPIES; ++i)
		if (strcmp( copies[ i ].str(), text ) != 0)
			++wrong;
	CHECK( wrong == 0 );								// every copy reads the text, past the limit too

	// the wave dies: most of the copies go, in the order they were made
	for (Int i = 0; i < COPIES - KEPT; ++i)
		copies[ i ].clear();

	// and the game goes on allocating blocks of that size
	std::vector<AsciiString> noise;
	noise.reserve( 64 );
	for (Int i = 0; i < 64; ++i)
	{
		AsciiString other;
		other.format( "other block %06d", i );		// 18 characters: the same size of block
		noise.push_back( other );
	}

	CHECK( strcmp( first.str(), text ) == 0 );		// the buffer outlives them: nobody freed it under its holders
	wrong = 0;
	for (Int i = COPIES - KEPT; i < COPIES; ++i)
		if (strcmp( copies[ i ].str(), text ) != 0)
			++wrong;
	CHECK( wrong == 0 );

	// every copy modifies its own string: none of that reaches the others
	for (Int i = COPIES - KEPT; i < COPIES; ++i)
		copies[ i ].concat( "!" );
	CHECK( strcmp( first.str(), text ) == 0 );
	copies.clear();
	CHECK( strcmp( first.str(), text ) == 0 );

	// and the text still copies, into a buffer that is shared as any other
	AsciiString again = first;
	CHECK( strcmp( again.str(), text ) == 0 );
}

static void unicodeShares( void )
{
	const WideChar *const text = u"EXSmokePuff.tga";
	UnicodeString first = UnicodeString( text );
	std::vector<UnicodeString> copies;
	copies.reserve( COPIES );
	for (Int i = 0; i < COPIES; ++i)
		copies.push_back( first );

	Int wrong = 0;
	for (Int i = 0; i < COPIES; ++i)
		if (WideCharCmp( copies[ i ].str(), text ) != 0)
			++wrong;
	CHECK( wrong == 0 );

	for (Int i = 0; i < COPIES - KEPT; ++i)
		copies[ i ].clear();

	std::vector<UnicodeString> noise;
	noise.reserve( 64 );
	for (Int i = 0; i < 64; ++i)
	{
		UnicodeString other;
		other.format( u"other block %06d", i );
		noise.push_back( other );
	}

	CHECK( WideCharCmp( first.str(), text ) == 0 );
	wrong = 0;
	for (Int i = COPIES - KEPT; i < COPIES; ++i)
		if (WideCharCmp( copies[ i ].str(), text ) != 0)
			++wrong;
	CHECK( wrong == 0 );
	copies.clear();
	CHECK( WideCharCmp( first.str(), text ) == 0 );
}

int main( void )
{
	initMemoryManager();
	asciiShares();
	unicodeShares();
	printf( "%s (%d failed)\n", s_failed ? "FAILED" : "OK", s_failed );
	return s_failed ? 1 : 0;
}

// What GameMemory.cpp, MemoryInit.cpp and the strings name that this test does not build.
CriticalSection *TheUnicodeStringCriticalSection = NULL;	// ScopedCriticalSection skips a null one
CriticalSection *TheDmaCriticalSection = NULL;
CriticalSection *TheMemoryPoolCriticalSection = NULL;
Bool JobSystem::isWorkerThread() { return FALSE; }
void JobSystem::noteWorkerAllocation() {}
void getExecutableDirectory( char *buf, size_t size, Bool ) { if (size > 0) buf[0] = 0; }	// no pool-size override
#ifdef ALLOW_DEBUG_UTILS
DEBUG_EXTERN_C void DebugInit( int ) {}		// the strings do not open the debug log; this test has none
#endif
DEBUG_EXTERN_C void ReleaseCrash( const char *reason ) { fprintf( stderr, "ReleaseCrash: %s\n", reason ); abort(); }	// a corrupt block header
#ifdef DEBUG_LOGGING
#include <stdarg.h>
DEBUG_EXTERN_C void DebugLog( const char *format, ... )
{
	va_list args;
	va_start( args, format );
	vfprintf( stderr, format, args );
	va_end( args );
}
#endif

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

// FILE: Prefetch.h ////////////////////////////////////////////////////////////////////////////////
// Desc:   Asking for a cache line ahead of its use.
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include <cstdint>

#if defined(_MSC_VER) && defined(_M_X64)
	#include <xmmintrin.h>
#elif defined(_MSC_VER) && defined(_M_ARM64)
	#include <intrin.h>
#endif

/** A hint that a cache line is about to be read.  It reads nothing the program sees and decides nothing, so
	* no result and no order can depend on it, and an address that is no longer good does no harm. */
inline void prefetchLine( const void *address )
{
#if defined(__GNUC__) || defined(__clang__)
	__builtin_prefetch( address );
#elif defined(_M_X64)
	_mm_prefetch( (const char *)address, _MM_HINT_T0 );
#elif defined(_M_ARM64)
	__prefetch( address );
#endif
}

/** Every line from the one first stands in to the one last begins in. */
inline void prefetchSpan( const void *first, const void *last )
{
	const std::uintptr_t LINE_BYTES = 64;
	for( std::uintptr_t line = (std::uintptr_t)first & ~(LINE_BYTES - 1); line <= (std::uintptr_t)last; line += LINE_BYTES )
		prefetchLine( (const void *)line );
}

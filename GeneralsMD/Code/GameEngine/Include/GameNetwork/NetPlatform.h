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

// NetPlatform.h //////////////////////////////////////////////////////////////
// The platform a player plays on, as the lobbies show it before his name: one letter on the wire,
// 'w' Windows, 'l' Linux, 'm' macOS, 'a' Android, 0 for unknown (an older build or server says none).
// The LAN carries it in LANMessage::hostName[1], the byte after the empty host name that every build
// writes as 0 and reads past; online it is the hello's "plat" and every card's.  Client drawing only:
// it never reaches game logic, a replay, the game options string or any CRC.

#pragma once

#include <stdlib.h>

/// a platform letter this build draws a mark for, else 0
inline char NetPlatformValid( char platform )
{
	return ( platform == 'w' || platform == 'l' || platform == 'm' || platform == 'a' ) ? platform : 0;
}

/** This build's own platform, known when it was compiled.  ZHR_FAKE_PLATFORM (w, l, m or a) in the
	* environment says another, so two copies on one machine can show two marks; unset, as it always is
	* for a player, it changes nothing. */
inline char NetLocalPlatform( void )
{
	static char platform = 0;
	if( platform == 0 )
	{
		const char *fake = getenv( "ZHR_FAKE_PLATFORM" );
		platform = fake ? NetPlatformValid( fake[ 0 ] ) : 0;
		if( platform == 0 )
		{
#if defined(__ANDROID__)
			platform = 'a';
#elif defined(__APPLE__)
			platform = 'm';
#elif defined(_WIN32)
			platform = 'w';
#else
			platform = 'l';
#endif
		}
	}
	return platform;
}

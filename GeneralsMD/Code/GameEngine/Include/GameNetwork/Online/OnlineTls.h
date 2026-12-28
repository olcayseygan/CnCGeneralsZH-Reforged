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

// FILE: OnlineTls.h //////////////////////////////////////////////////////////////////////////////
// Desc:   One TLS connection, from the name to the bytes: the online line's and the map downloads'.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ONLINE_TLS_H_
#define _ONLINE_TLS_H_

#include <atomic>
#include <string>

struct mbedtls_x509_crt;

/* Blocking, on the thread that made it, and it looks at the stop flag every few milliseconds: open(), and
	 every read(), comes back soon after the flag is raised.  TLS 1.2 only; the .cpp says why. */
class OnlineTls
{
public:
	explicit OnlineTls( const std::atomic<bool> &stop );
	~OnlineTls();

	/* Name lookup, connect and handshake, the certificate checked against ca and the host's name.  Empty when
		 it is open, else why not.  Once per object.  A port that does not answer is followed by fallbackPort,
		 0 for none. */
	std::string open( const std::string &host, unsigned short port, unsigned short fallbackPort, mbedtls_x509_crt &ca );

	/* mbedTLS's result: bytes moved when above 0, else a code for the three below.  A read waits 20 ms at most
		 and is then a retry. */
	int read( char *bytes, size_t count );
	int write( const char *bytes, size_t count );

	void sayGoodbye();		///< the TLS close, for a hang up the other end should not take for a break

	static bool isRetry( int code );		///< nothing went wrong, ask again
	static bool isEnd( int code );			///< the other end closed the connection
	static std::string describe( int code );

	static long long nowMS();		///< a steady clock

private:
	OnlineTls( const OnlineTls & );
	OnlineTls &operator=( const OnlineTls & );

	const std::atomic<bool> &m_stop;
	struct State;
	State *m_state;
};

#endif // _ONLINE_TLS_H_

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

// FILE: OnlineTls.cpp ////////////////////////////////////////////////////////////////////////////
// Desc:   One TLS connection, from the name to the bytes: the online line's and the map downloads'.
///////////////////////////////////////////////////////////////////////////////////////////////////

/* In the onlineconnection library with OnlineConnection.cpp and MapSite.cpp, and like them knows nothing
	 of the engine. */

#include "GameNetwork/Online/OnlineTls.h"

#include <chrono>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
	#ifndef WIN32_LEAN_AND_MEAN
		#define WIN32_LEAN_AND_MEAN
	#endif
	#ifndef NOMINMAX
		#define NOMINMAX
	#endif
	#include <winsock2.h>
	#include <ws2tcpip.h>
	typedef SOCKET OnlineSocket;
	#define ONLINE_BAD_SOCKET INVALID_SOCKET
	static void closeSocket( OnlineSocket s ) { closesocket( s ); }
	static bool connectPending() { return WSAGetLastError() == WSAEWOULDBLOCK; }
	static void setBlocking( OnlineSocket s, bool block ) { u_long on = block ? 0 : 1; ioctlsocket( s, FIONBIO, &on ); }
	typedef int OnlineSockLen;
#else
	#include <errno.h>
	#include <fcntl.h>
	#include <netdb.h>
	#include <netinet/in.h>
	#include <sys/select.h>
	#include <sys/socket.h>
	#include <unistd.h>
	typedef int OnlineSocket;
	#define ONLINE_BAD_SOCKET (-1)
	static void closeSocket( OnlineSocket s ) { ::close( s ); }
	static bool connectPending() { return errno == EINPROGRESS || errno == EINTR; }
	static void setBlocking( OnlineSocket s, bool block )
	{
		const int flags = fcntl( s, F_GETFL, 0 );
		fcntl( s, F_SETFL, block ? (flags & ~O_NONBLOCK) : (flags | O_NONBLOCK) );
	}
	typedef socklen_t OnlineSockLen;
#endif

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/entropy.h"
#include "mbedtls/error.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/ssl.h"
#include "mbedtls/x509_crt.h"

/* ponytail: TLS 1.2 only.  The stock mbedtls_config.h has no MBEDTLS_THREADING_C, and mbedTLS 3.6 runs
	 TLS 1.3 on PSA's global key store, which is only safe from one thread at a time; test_online's server,
	 the online line and the map downloads each run on their own.  TLS 1.2 keeps every piece of state in the connection's own
	 contexts.  Lift it with MBEDTLS_THREADING_C (an ALT mutex on Windows, which has no pthread). */
static const int READ_SLICE_MS = 20;				// how long a read waits before the queue to send is looked at again
static const int CONNECT_TIMEOUT_MS = 6000;			// per port: a SYN lost once is resent at 3 s, so a live path is in by then
static const int HANDSHAKE_TIMEOUT_MS = 10000;

std::string OnlineTls::describe( int code )
{
	char text[ 160 ];
	mbedtls_strerror( code, text, sizeof( text ) );
	return text;
}

long long OnlineTls::nowMS()
{
	return std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::steady_clock::now().time_since_epoch() ).count();
}

/* mbedtls_net_connect would do, but it blocks until the operating system gives up on an address, 21 s
	 on Windows, and a game being closed would wait that out.  This one tries each address in turn on a
	 non-blocking socket and looks at the stop flag every 50 ms. */
static std::string openSocket( const std::string &host, unsigned short port, const std::atomic<bool> &stop, int &fd )
{
	char service[ 8 ];
	snprintf( service, sizeof( service ), "%u", port );
	addrinfo hints;
	memset( &hints, 0, sizeof( hints ) );
	hints.ai_family = AF_UNSPEC;
	hints.ai_socktype = SOCK_STREAM;
	hints.ai_protocol = IPPROTO_TCP;
	addrinfo *list = NULL;
	if (getaddrinfo( host.c_str(), service, &hints, &list ) != 0 || list == NULL)
		return "could not resolve " + host;

	const long long deadline = OnlineTls::nowMS() + CONNECT_TIMEOUT_MS;
	std::string why = "could not reach " + host + ":" + service;
	for (addrinfo *a = list; a != NULL && !stop && OnlineTls::nowMS() < deadline; a = a->ai_next)
	{
		OnlineSocket s = socket( a->ai_family, a->ai_socktype, a->ai_protocol );
		if (s == ONLINE_BAD_SOCKET)
			continue;
#ifdef SO_NOSIGPIPE
		const int one = 1;
		setsockopt( s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof( one ) );
#endif
		setBlocking( s, false );
		bool connected = ::connect( s, a->ai_addr, (OnlineSockLen)a->ai_addrlen ) == 0;
		bool waiting = !connected && connectPending();
		while (waiting && !stop && OnlineTls::nowMS() < deadline)
		{
			fd_set writable, failed;
			FD_ZERO( &writable );
			FD_ZERO( &failed );
			FD_SET( s, &writable );
			FD_SET( s, &failed );
			timeval slice = { 0, 50000 };
			const int ready = select( (int)s + 1, NULL, &writable, &failed, &slice );
			if (ready < 0)
				break;
			if (ready == 0)
				continue;
			int problem = 0;
			OnlineSockLen size = sizeof( problem );
			getsockopt( s, SOL_SOCKET, SO_ERROR, (char *)&problem, &size );
			connected = problem == 0 && FD_ISSET( s, &writable );
			waiting = false;
		}
		if (connected)
		{
			setBlocking( s, true );
			fd = (int)s;		// mbedtls_net_context keeps a socket as int, Windows' SOCKET included
			freeaddrinfo( list );
			return std::string();
		}
		closeSocket( s );
	}
	freeaddrinfo( list );
	return why;
}

// mbedtls_net_send writes with write(), and a peer gone away then raises SIGPIPE, which kills a process
// on Linux.  MSG_NOSIGNAL is Linux's way out, SO_NOSIGPIPE above macOS's; Windows has no signal.
static int sendBio( void *context, const unsigned char *bytes, size_t count )
{
#ifdef MSG_NOSIGNAL
	const int fd = ((mbedtls_net_context *)context)->fd;
	const ssize_t sent = ::send( fd, bytes, count, MSG_NOSIGNAL );
	if (sent >= 0)
		return (int)sent;
	if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)
		return MBEDTLS_ERR_SSL_WANT_WRITE;
	if (errno == EPIPE || errno == ECONNRESET)
		return MBEDTLS_ERR_NET_CONN_RESET;
	return MBEDTLS_ERR_NET_SEND_FAILED;
#else
	return mbedtls_net_send( context, bytes, count );
#endif
}

bool OnlineTls::isRetry( int code )
{
	return code == MBEDTLS_ERR_SSL_WANT_READ || code == MBEDTLS_ERR_SSL_WANT_WRITE
		|| code == MBEDTLS_ERR_SSL_TIMEOUT || code == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET;
}

bool OnlineTls::isEnd( int code )
{
	return code == 0 || code == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY;
}

struct OnlineTls::State
{
	mbedtls_net_context net;
	mbedtls_ssl_context ssl;
	mbedtls_ssl_config conf;
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context random;
};

OnlineTls::OnlineTls( const std::atomic<bool> &stop ) : m_stop( stop ), m_state( new State )
{
#ifdef _WIN32
	WSADATA wsa;
	WSAStartup( MAKEWORD( 2, 2 ), &wsa );
#endif
	mbedtls_net_init( &m_state->net );
	mbedtls_ssl_init( &m_state->ssl );
	mbedtls_ssl_config_init( &m_state->conf );
	mbedtls_entropy_init( &m_state->entropy );
	mbedtls_ctr_drbg_init( &m_state->random );
}

OnlineTls::~OnlineTls()
{
	mbedtls_net_free( &m_state->net );
	mbedtls_ssl_free( &m_state->ssl );
	mbedtls_ssl_config_free( &m_state->conf );
	mbedtls_ctr_drbg_free( &m_state->random );
	mbedtls_entropy_free( &m_state->entropy );
	delete m_state;
#ifdef _WIN32
	WSACleanup();
#endif
}

std::string OnlineTls::open( const std::string &host, unsigned short port, unsigned short fallbackPort, mbedtls_x509_crt &ca )
{
	mbedtls_net_context &net = m_state->net;
	mbedtls_ssl_context &ssl = m_state->ssl;
	mbedtls_ssl_config &conf = m_state->conf;
	int code = 0;
	static const char personal[] = "zhr online";
	if ((code = mbedtls_ctr_drbg_seed( &m_state->random, mbedtls_entropy_func, &m_state->entropy,
			(const unsigned char *)personal, sizeof( personal ) - 1 )) != 0)
		return "no random source: " + describe( code );

	std::string why = openSocket( host, port, m_stop, net.fd );
	// a name that resolves and a port that does not answer: the network filters that port, so the fallback
	if (!why.empty() && fallbackPort != 0 && fallbackPort != port && !m_stop && why.compare( 0, 15, "could not reach" ) == 0)
	{
		const std::string second = openSocket( host, fallbackPort, m_stop, net.fd );
		why = second.empty() ? second : why + ", " + second;
	}
	if (!why.empty())
		return why;

	if ((code = mbedtls_ssl_config_defaults( &conf, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM,
			MBEDTLS_SSL_PRESET_DEFAULT )) != 0)
		return describe( code );
	mbedtls_ssl_conf_authmode( &conf, MBEDTLS_SSL_VERIFY_REQUIRED );
	mbedtls_ssl_conf_ca_chain( &conf, &ca, NULL );
	mbedtls_ssl_conf_rng( &conf, mbedtls_ctr_drbg_random, &m_state->random );
	mbedtls_ssl_conf_max_tls_version( &conf, MBEDTLS_SSL_VERSION_TLS1_2 );
	mbedtls_ssl_conf_read_timeout( &conf, READ_SLICE_MS );
	if ((code = mbedtls_ssl_setup( &ssl, &conf )) != 0
		|| (code = mbedtls_ssl_set_hostname( &ssl, host.c_str() )) != 0)
		return describe( code );
	mbedtls_ssl_set_bio( &ssl, &net, sendBio, NULL, mbedtls_net_recv_timeout );

	const long long deadline = nowMS() + HANDSHAKE_TIMEOUT_MS;
	while ((code = mbedtls_ssl_handshake( &ssl )) != 0 && isRetry( code ) && !m_stop && nowMS() < deadline)
		;
	if (code == 0)
		return std::string();
	if (code == MBEDTLS_ERR_X509_CERT_VERIFY_FAILED)
	{
		char text[ 512 ];
		mbedtls_x509_crt_verify_info( text, sizeof( text ), "", mbedtls_ssl_get_verify_result( &ssl ) );
		why = "the server's certificate was refused: " + std::string( text );
		while (!why.empty() && (why[ why.size() - 1 ] == '\n'))
			why.erase( why.size() - 1 );
		return why;
	}
	if (isRetry( code ))
		return "the TLS handshake timed out";
	return "the TLS handshake failed: " + describe( code );
}

int OnlineTls::write( const char *bytes, size_t count )
{
	return mbedtls_ssl_write( &m_state->ssl, (const unsigned char *)bytes, count );
}

int OnlineTls::read( char *bytes, size_t count )
{
	return mbedtls_ssl_read( &m_state->ssl, (unsigned char *)bytes, count );
}

void OnlineTls::sayGoodbye()
{
	mbedtls_ssl_close_notify( &m_state->ssl );
}

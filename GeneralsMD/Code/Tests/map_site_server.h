// The site of the map tests, for test_map_site.cpp and test_online.cpp: a TLS server in this process that
// serves map_site_fixture.inc's list and files, cuts a line and spoils a file when it is told to, and keeps
// count of what it was asked.

#pragma once

#ifndef _MAP_SITE_SERVER_H_
#define _MAP_SITE_SERVER_H_

#include "map_site_fixture.inc"

#include <atomic>
#include <map>
#include <mutex>
#include <stdio.h>
#include <string>
#include <string.h>
#include <thread>

#ifdef _WIN32
	#ifndef WIN32_LEAN_AND_MEAN
		#define WIN32_LEAN_AND_MEAN
	#endif
	#ifndef NOMINMAX
		#define NOMINMAX
	#endif
	#include <winsock2.h>
	typedef int TestSiteSockLen;
#else
	#include <netinet/in.h>
	#include <sys/socket.h>
	typedef socklen_t TestSiteSockLen;
#endif

#include "mbedtls/base64.h"
#include "mbedtls/net_sockets.h"
#include "mbedtls/ssl.h"
#include "online_test_pki.h"

struct TestSite
{
	struct Reply
	{
		std::string head, body;
		int status;
		Reply() : status( 200 ) {}
	};

	mbedtls_net_context listener;
	mbedtls_x509_crt chain;
	unsigned short port;
	std::atomic<bool> stop;
	std::thread thread;

	std::mutex lock;		// of the rest, which the test changes while the site serves
	std::map<std::string, Reply> replies;
	std::map<std::string, int> asked;			// requests by path
	std::map<std::string, int> cutOnce;		// path to how much of the body goes out before the line is dropped
	std::map<std::string, int> spoilOnce;	// path to the byte that goes out wrong
	bool chunked, hangUpAfterEach;
	int lines;														// connections taken
	std::string lastTag;

	TestSite() : port( 0 ), stop( false ), chunked( false ), hangUpAfterEach( false ), lines( 0 )
	{
		mbedtls_net_init( &listener );
		mbedtls_x509_crt_init( &chain );
		for (size_t i = 0; i < sizeof( SITE_FILES ) / sizeof( SITE_FILES[ 0 ] ); ++i)
		{
			std::string bytes( strlen( SITE_FILES[ i ].base64 ), '\0' );
			size_t made = 0;
			mbedtls_base64_decode( (unsigned char *)&bytes[ 0 ], bytes.size(), &made, (const unsigned char *)SITE_FILES[ i ].base64, bytes.size() );
			bytes.resize( made );
			replies[ SITE_FILES[ i ].path ].body = bytes;
		}
		list( FIRST_LIST, FIRST_LIST_SIGNATURE, "\"one\"" );
	}
	~TestSite()
	{
		shut();
		mbedtls_x509_crt_free( &chain );
	}

	void list( const std::string &body, const std::string &signature, const std::string &tag )
	{
		std::lock_guard<std::mutex> guard( lock );
		Reply &r = replies[ "/api/maps" ];
		r.body = body;
		r.head = "x-SIGNATURE:  " + signature + "\r\nETag: " + tag + "\r\n";
		lastTag = tag;
	}
	int count( const std::string &path )
	{
		std::lock_guard<std::mutex> guard( lock );
		return asked[ path ];
	}
	std::string address() const { return "https://127.0.0.1:" + std::to_string( port ) + "/api/maps"; }

	bool start()
	{
		const std::string &pem = pki().serverPem;
		if (mbedtls_x509_crt_parse( &chain, (const unsigned char *)pem.c_str(), pem.size() + 1 ) != 0
			|| mbedtls_net_bind( &listener, "127.0.0.1", port == 0 ? "0" : std::to_string( port ).c_str(), MBEDTLS_NET_PROTO_TCP ) != 0)
			return false;
		sockaddr_in where;
		TestSiteSockLen size = sizeof( where );
		if (getsockname( listener.fd, (sockaddr *)&where, &size ) != 0)
			return false;
		port = ntohs( where.sin_port );
		thread = std::thread( &TestSite::serve, this );
		return true;
	}
	void shut()
	{
		stop = true;
		if (thread.joinable())
			thread.join();
		mbedtls_net_free( &listener );
	}

	void serve()
	{
		mbedtls_entropy_context entropy;
		mbedtls_ctr_drbg_context random;
		mbedtls_entropy_init( &entropy );
		mbedtls_ctr_drbg_init( &random );
		mbedtls_ctr_drbg_seed( &random, mbedtls_entropy_func, &entropy, NULL, 0 );
		while (!stop)
			if (mbedtls_net_poll( &listener, MBEDTLS_NET_POLL_READ, 20 ) & MBEDTLS_NET_POLL_READ)
				one( random );
		mbedtls_ctr_drbg_free( &random );
		mbedtls_entropy_free( &entropy );
	}

	void one( mbedtls_ctr_drbg_context &random )
	{
		mbedtls_net_context client;
		mbedtls_ssl_context ssl;
		mbedtls_ssl_config conf;
		mbedtls_net_init( &client );
		mbedtls_ssl_init( &ssl );
		mbedtls_ssl_config_init( &conf );
		int code = -1;
		if (mbedtls_net_accept( &listener, &client, NULL, 0, NULL ) == 0
			&& mbedtls_ssl_config_defaults( &conf, MBEDTLS_SSL_IS_SERVER, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT ) == 0)
		{
			mbedtls_ssl_conf_rng( &conf, mbedtls_ctr_drbg_random, &random );
			mbedtls_ssl_conf_max_tls_version( &conf, MBEDTLS_SSL_VERSION_TLS1_2 );		// as the client; OnlineTls.cpp says why
			mbedtls_ssl_conf_read_timeout( &conf, 20 );
			if (mbedtls_ssl_conf_own_cert( &conf, &chain, &pki().serverKey ) == 0 && mbedtls_ssl_setup( &ssl, &conf ) == 0)
			{
				mbedtls_ssl_set_bio( &ssl, &client, mbedtls_net_send, NULL, mbedtls_net_recv_timeout );
				while ((code = mbedtls_ssl_handshake( &ssl )) != 0 && again( code ) && !stop)
					;
			}
		}
		if (code == 0)
		{
			{
				std::lock_guard<std::mutex> guard( lock );
				++lines;
			}
			std::string in;
			while (!stop && answer( ssl, in ))
				;
		}
		mbedtls_net_free( &client );
		mbedtls_ssl_free( &ssl );
		mbedtls_ssl_config_free( &conf );
	}

	static bool again( int code )
	{
		return code == MBEDTLS_ERR_SSL_WANT_READ || code == MBEDTLS_ERR_SSL_WANT_WRITE || code == MBEDTLS_ERR_SSL_TIMEOUT;
	}

	void send( mbedtls_ssl_context &ssl, const std::string &bytes )
	{
		for (size_t done = 0; done < bytes.size() && !stop; )
		{
			const int n = mbedtls_ssl_write( &ssl, (const unsigned char *)bytes.data() + done, bytes.size() - done );
			if (n > 0)
				done += n;
			else if (!again( n ))
				return;
		}
	}

	// one request, one answer; false when the line is over
	bool answer( mbedtls_ssl_context &ssl, std::string &in )
	{
		size_t end;
		while ((end = in.find( "\r\n\r\n" )) == std::string::npos)
		{
			unsigned char bytes[ 1024 ];
			const int n = mbedtls_ssl_read( &ssl, bytes, sizeof( bytes ) );
			if (n > 0)
				in.append( (const char *)bytes, n );
			else if (stop || !again( n ))
				return false;
		}
		const std::string request = in.substr( 0, end + 2 );
		in.erase( 0, end + 4 );
		const std::string path = request.substr( 4, request.find( ' ', 4 ) - 4 );

		Reply reply;
		int cut = -1;
		bool pieces, over;
		{
			std::lock_guard<std::mutex> guard( lock );
			++asked[ path ];
			if (replies.count( path ) == 0)
				reply.status = 404;
			else
				reply = replies[ path ];
			if (path == "/api/maps" && request.find( "If-None-Match: " + lastTag + "\r\n" ) != std::string::npos)
			{
				reply.status = 304;
				reply.body.clear();
			}
			if (cutOnce.count( path ))
			{
				cut = cutOnce[ path ];
				cutOnce.erase( path );
			}
			if (spoilOnce.count( path ))
			{
				reply.body[ spoilOnce[ path ] ] ^= 0x40;
				spoilOnce.erase( path );
			}
			pieces = chunked;
			over = hangUpAfterEach;
		}
		std::string head = "HTTP/1.1 " + std::to_string( reply.status ) + " Whatever\r\n" + reply.head;
		if (reply.status == 304)
			head += "\r\n";
		else if (pieces)
		{
			head += "Transfer-Encoding: chunked\r\n\r\n";
			std::string body;
			for (size_t at = 0; at < reply.body.size(); at += 700)
			{
				const std::string piece = reply.body.substr( at, 700 );
				char size[ 32 ];
				snprintf( size, sizeof( size ), "%X;x=y\r\n", (unsigned)piece.size() );
				body += size + piece + "\r\n";
			}
			reply.body = body + "0\r\nTrailer: x\r\n\r\n";
		}
		else
			head += "Content-Length: " + std::to_string( reply.body.size() ) + "\r\n\r\n";
		send( ssl, head + (cut < 0 ? reply.body : reply.body.substr( 0, cut )) );
		return cut < 0 && !over;
	}
};

#endif // _MAP_SITE_SERVER_H_

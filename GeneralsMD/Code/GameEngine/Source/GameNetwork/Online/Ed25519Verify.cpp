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

// FILE: Ed25519Verify.cpp ////////////////////////////////////////////////////////////////////////
// Desc:   Checks an ed25519 signature, which mbedTLS 3.6 cannot.
///////////////////////////////////////////////////////////////////////////////////////////////////

/* The curve arithmetic follows TweetNaCl 20140427 (Bernstein, van Gastel, Janssen, Lange, Schwabe and
	 Smetsers, public domain), the verifying half of it.  SHA-512 is mbedTLS's. */

#include "GameNetwork/Online/Ed25519Verify.h"

#include <string.h>

#include "mbedtls/sha512.h"

typedef long long FieldLimb;
typedef FieldLimb Field[ 16 ];		// a number mod 2^255 - 19 in sixteen limbs of 16 bits, loosely carried

static const Field ZERO = { 0 };
static const Field ONE = { 1 };
static const Field CURVE_D = { 0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
	0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203 };
static const Field CURVE_2D = { 0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
	0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406 };
static const Field BASE_X = { 0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
	0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169 };
static const Field BASE_Y = { 0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
	0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666 };
static const Field ROOT_OF_MINUS_ONE = { 0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
	0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83 };

// the order of the base point, little endian
static const unsigned char ORDER[ 32 ] = { 0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2,
	0xde, 0xf9, 0xde, 0x14, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10 };

static void set( Field out, const Field a )
{
	for (int i = 0; i < 16; ++i)
		out[ i ] = a[ i ];
}

static void carry( Field o )
{
	for (int i = 0; i < 16; ++i)
	{
		o[ i ] += 1LL << 16;
		const FieldLimb c = o[ i ] >> 16;
		o[ (i + 1) * (i < 15) ] += c - 1 + 37 * (c - 1) * (i == 15);
		o[ i ] -= c * (1LL << 16);
	}
}

// p and q trade places when swap is 1
static void swapIf( Field p, Field q, int swap )
{
	const FieldLimb mask = ~((FieldLimb)swap - 1);
	for (int i = 0; i < 16; ++i)
	{
		const FieldLimb t = mask & (p[ i ] ^ q[ i ]);
		p[ i ] ^= t;
		q[ i ] ^= t;
	}
}

static void pack( unsigned char out[ 32 ], const Field n )
{
	Field m, t;
	set( t, n );
	carry( t );
	carry( t );
	carry( t );
	for (int j = 0; j < 2; ++j)
	{
		m[ 0 ] = t[ 0 ] - 0xffed;
		for (int i = 1; i < 15; ++i)
		{
			m[ i ] = t[ i ] - 0xffff - ((m[ i - 1 ] >> 16) & 1);
			m[ i - 1 ] &= 0xffff;
		}
		m[ 15 ] = t[ 15 ] - 0x7fff - ((m[ 14 ] >> 16) & 1);
		const int borrowed = (int)((m[ 15 ] >> 16) & 1);
		m[ 14 ] &= 0xffff;
		swapIf( t, m, 1 - borrowed );
	}
	for (int i = 0; i < 16; ++i)
	{
		out[ 2 * i ] = (unsigned char)(t[ i ] & 0xff);
		out[ 2 * i + 1 ] = (unsigned char)(t[ i ] >> 8);
	}
}

static bool differ( const Field a, const Field b )
{
	unsigned char c[ 32 ], d[ 32 ];
	pack( c, a );
	pack( d, b );
	return memcmp( c, d, 32 ) != 0;
}

static int parity( const Field a )
{
	unsigned char d[ 32 ];
	pack( d, a );
	return d[ 0 ] & 1;
}

static void unpack( Field out, const unsigned char n[ 32 ] )
{
	for (int i = 0; i < 16; ++i)
		out[ i ] = n[ 2 * i ] + ((FieldLimb)n[ 2 * i + 1 ] << 8);
	out[ 15 ] &= 0x7fff;
}

static void add( Field o, const Field a, const Field b )
{
	for (int i = 0; i < 16; ++i)
		o[ i ] = a[ i ] + b[ i ];
}

static void subtract( Field o, const Field a, const Field b )
{
	for (int i = 0; i < 16; ++i)
		o[ i ] = a[ i ] - b[ i ];
}

static void multiply( Field o, const Field a, const Field b )
{
	FieldLimb t[ 31 ] = { 0 };
	for (int i = 0; i < 16; ++i)
		for (int j = 0; j < 16; ++j)
			t[ i + j ] += a[ i ] * b[ j ];
	for (int i = 0; i < 15; ++i)
		t[ i ] += 38 * t[ i + 16 ];
	for (int i = 0; i < 16; ++i)
		o[ i ] = t[ i ];
	carry( o );
	carry( o );
}

static void square( Field o, const Field a )
{
	multiply( o, a, a );
}

static void invert( Field o, const Field in )
{
	Field c;
	set( c, in );
	for (int a = 253; a >= 0; --a)
	{
		square( c, c );
		if (a != 2 && a != 4)
			multiply( c, c, in );
	}
	set( o, c );
}

// in to the power of (p - 5) / 8, on the way to a square root
static void powerForRoot( Field o, const Field in )
{
	Field c;
	set( c, in );
	for (int a = 250; a >= 0; --a)
	{
		square( c, c );
		if (a != 1)
			multiply( c, c, in );
	}
	set( o, c );
}

// a point as X, Y, Z, T with x = X/Z, y = Y/Z, xy = T/Z
static void addPoint( Field p[ 4 ], Field q[ 4 ] )
{
	Field a, b, c, d, t, e, f, g, h;
	subtract( a, p[ 1 ], p[ 0 ] );
	subtract( t, q[ 1 ], q[ 0 ] );
	multiply( a, a, t );
	add( b, p[ 0 ], p[ 1 ] );
	add( t, q[ 0 ], q[ 1 ] );
	multiply( b, b, t );
	multiply( c, p[ 3 ], q[ 3 ] );
	multiply( c, c, CURVE_2D );
	multiply( d, p[ 2 ], q[ 2 ] );
	add( d, d, d );
	subtract( e, b, a );
	subtract( f, d, c );
	add( g, d, c );
	add( h, b, a );
	multiply( p[ 0 ], e, f );
	multiply( p[ 1 ], h, g );
	multiply( p[ 2 ], g, f );
	multiply( p[ 3 ], e, h );
}

static void packPoint( unsigned char out[ 32 ], Field p[ 4 ] )
{
	Field x, y, z;
	invert( z, p[ 2 ] );
	multiply( x, p[ 0 ], z );
	multiply( y, p[ 1 ], z );
	pack( out, y );
	out[ 31 ] ^= parity( x ) << 7;
}

static void scale( Field p[ 4 ], Field q[ 4 ], const unsigned char s[ 32 ] )
{
	set( p[ 0 ], ZERO );
	set( p[ 1 ], ONE );
	set( p[ 2 ], ONE );
	set( p[ 3 ], ZERO );
	for (int i = 255; i >= 0; --i)
	{
		const int bit = (s[ i / 8 ] >> (i & 7)) & 1;
		for (int k = 0; k < 4; ++k)
			swapIf( p[ k ], q[ k ], bit );
		addPoint( q, p );
		addPoint( p, p );
		for (int k = 0; k < 4; ++k)
			swapIf( p[ k ], q[ k ], bit );
	}
}

static void scaleBase( Field p[ 4 ], const unsigned char s[ 32 ] )
{
	Field q[ 4 ];
	set( q[ 0 ], BASE_X );
	set( q[ 1 ], BASE_Y );
	set( q[ 2 ], ONE );
	multiply( q[ 3 ], BASE_X, BASE_Y );
	scale( p, q, s );
}

// the key's point, negated; false when the bytes name no point of the curve
static bool unpackNegated( Field r[ 4 ], const unsigned char key[ 32 ] )
{
	Field t, check, num, den, den2, den4, den6;
	set( r[ 2 ], ONE );
	unpack( r[ 1 ], key );
	square( num, r[ 1 ] );
	multiply( den, num, CURVE_D );
	subtract( num, num, r[ 2 ] );
	add( den, r[ 2 ], den );

	square( den2, den );
	square( den4, den2 );
	multiply( den6, den4, den2 );
	multiply( t, den6, num );
	multiply( t, t, den );

	powerForRoot( t, t );
	multiply( t, t, num );
	multiply( t, t, den );
	multiply( t, t, den );
	multiply( r[ 0 ], t, den );

	square( check, r[ 0 ] );
	multiply( check, check, den );
	if (differ( check, num ))
		multiply( r[ 0 ], r[ 0 ], ROOT_OF_MINUS_ONE );

	square( check, r[ 0 ] );
	multiply( check, check, den );
	if (differ( check, num ))
		return false;

	if (parity( r[ 0 ] ) == (key[ 31 ] >> 7))
		subtract( r[ 0 ], ZERO, r[ 0 ] );
	multiply( r[ 3 ], r[ 0 ], r[ 1 ] );
	return true;
}

// a 64-byte little endian number mod ORDER
static void reduce( unsigned char out[ 32 ], const unsigned char in[ 64 ] )
{
	long long x[ 64 ];
	for (int i = 0; i < 64; ++i)
		x[ i ] = in[ i ];
	long long c;
	for (int i = 63; i >= 32; --i)
	{
		c = 0;
		int j;
		for (j = i - 32; j < i - 12; ++j)
		{
			x[ j ] += c - 16 * x[ i ] * ORDER[ j - (i - 32) ];
			c = (x[ j ] + 128) >> 8;
			x[ j ] -= c * 256;
		}
		x[ j ] += c;
		x[ i ] = 0;
	}
	c = 0;
	for (int j = 0; j < 32; ++j)
	{
		x[ j ] += c - (x[ 31 ] >> 4) * ORDER[ j ];
		c = x[ j ] >> 8;
		x[ j ] &= 255;
	}
	for (int j = 0; j < 32; ++j)
		x[ j ] -= c * ORDER[ j ];
	for (int i = 0; i < 32; ++i)
	{
		x[ i + 1 ] += x[ i ] >> 8;
		out[ i ] = (unsigned char)(x[ i ] & 255);
	}
}

// RFC 8032 refuses a second half at or above the order: with it one signature could be written two ways
static bool belowOrder( const unsigned char s[ 32 ] )
{
	for (int i = 31; i >= 0; --i)
		if (s[ i ] != ORDER[ i ])
			return s[ i ] < ORDER[ i ];
	return false;
}

bool Ed25519Verify( const unsigned char signature[ ED25519_SIGNATURE_BYTES ], const unsigned char *message, size_t count,
	const unsigned char key[ ED25519_KEY_BYTES ] )
{
	Field p[ 4 ], q[ 4 ];
	if (!belowOrder( signature + 32 ) || !unpackNegated( q, key ))
		return false;

	unsigned char wide[ 64 ], hash[ 32 ], again[ 32 ];
	mbedtls_sha512_context sha;
	mbedtls_sha512_init( &sha );
	const bool hashed = mbedtls_sha512_starts( &sha, 0 ) == 0
		&& mbedtls_sha512_update( &sha, signature, 32 ) == 0
		&& mbedtls_sha512_update( &sha, key, 32 ) == 0
		&& mbedtls_sha512_update( &sha, message, count ) == 0
		&& mbedtls_sha512_finish( &sha, wide ) == 0;
	mbedtls_sha512_free( &sha );
	if (!hashed)
		return false;

	reduce( hash, wide );
	scale( p, q, hash );
	scaleBase( q, signature + 32 );
	addPoint( p, q );
	packPoint( again, p );
	return memcmp( signature, again, 32 ) == 0;
}

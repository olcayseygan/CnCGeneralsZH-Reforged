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

// FILE: Ed25519Verify.h //////////////////////////////////////////////////////////////////////////
// Desc:   Checks an ed25519 signature, which mbedTLS 3.6 cannot.
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#ifndef _ED25519_VERIFY_H_
#define _ED25519_VERIFY_H_

#include <stddef.h>

enum { ED25519_KEY_BYTES = 32, ED25519_SIGNATURE_BYTES = 64 };

/* Pure ed25519 (RFC 8032) over the message as it is, the kind sodium_crypto_sign_detached makes.  Verifying
	 only: nothing here is secret, so nothing here is constant time on purpose. */
bool Ed25519Verify( const unsigned char signature[ ED25519_SIGNATURE_BYTES ], const unsigned char *message, size_t count,
	const unsigned char key[ ED25519_KEY_BYTES ] );

#endif // _ED25519_VERIFY_H_

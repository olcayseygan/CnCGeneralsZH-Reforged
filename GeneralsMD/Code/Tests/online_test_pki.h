/*
 * The CA and the server certificate the loopback TLS tests use (test_online, test_map_site), made on the
 * spot: no key or certificate is committed and nothing expires.
 */

#pragma once

#include <string>

#include "mbedtls/ctr_drbg.h"
#include "mbedtls/ecp.h"
#include "mbedtls/entropy.h"
#include "mbedtls/pk.h"
#include "mbedtls/x509_crt.h"

static const char *TEST_CA_NAME = "CN=Zero Hour Reforged test CA (test only),O=test_online";

struct TestPki
{
	bool ok;
	mbedtls_entropy_context entropy;
	mbedtls_ctr_drbg_context random;
	mbedtls_pk_context caKey, otherCaKey, serverKey;
	std::string caPem, otherCaPem, serverPem;
};

static bool makeKey( mbedtls_pk_context &key, mbedtls_ctr_drbg_context &random )
{
	return mbedtls_pk_setup( &key, mbedtls_pk_info_from_type( MBEDTLS_PK_ECKEY ) ) == 0
		&& mbedtls_ecp_gen_key( MBEDTLS_ECP_DP_SECP256R1, mbedtls_pk_ec( key ), mbedtls_ctr_drbg_random, &random ) == 0;
}

static std::string makeCertificate( mbedtls_pk_context &subjectKey, const char *subject, mbedtls_pk_context &issuerKey,
																		const char *issuer, unsigned char serial, bool authority, mbedtls_ctr_drbg_context &random )
{
	mbedtls_x509write_cert crt;
	mbedtls_x509write_crt_init( &crt );
	unsigned char pem[ 4096 ];
	mbedtls_x509write_crt_set_version( &crt, MBEDTLS_X509_CRT_VERSION_3 );
	mbedtls_x509write_crt_set_md_alg( &crt, MBEDTLS_MD_SHA256 );
	mbedtls_x509write_crt_set_subject_key( &crt, &subjectKey );
	mbedtls_x509write_crt_set_issuer_key( &crt, &issuerKey );
	const bool ok = mbedtls_x509write_crt_set_serial_raw( &crt, &serial, 1 ) == 0
		&& mbedtls_x509write_crt_set_validity( &crt, "20250101000000", "20991231235959" ) == 0
		&& mbedtls_x509write_crt_set_subject_name( &crt, subject ) == 0
		&& mbedtls_x509write_crt_set_issuer_name( &crt, issuer ) == 0
		&& mbedtls_x509write_crt_set_basic_constraints( &crt, authority ? 1 : 0, -1 ) == 0
		&& mbedtls_x509write_crt_set_key_usage( &crt, authority
				? (MBEDTLS_X509_KU_KEY_CERT_SIGN | MBEDTLS_X509_KU_CRL_SIGN) : MBEDTLS_X509_KU_DIGITAL_SIGNATURE ) == 0
		&& mbedtls_x509write_crt_pem( &crt, pem, sizeof( pem ), mbedtls_ctr_drbg_random, &random ) == 0;
	mbedtls_x509write_crt_free( &crt );
	return ok ? std::string( (const char *)pem ) : std::string();
}

// made once and kept for the run; nothing of it is written anywhere
static TestPki &pki()
{
	static TestPki p;
	static bool made = false;
	if (made)
		return p;
	made = true;
	mbedtls_entropy_init( &p.entropy );
	mbedtls_ctr_drbg_init( &p.random );
	mbedtls_pk_init( &p.caKey );
	mbedtls_pk_init( &p.otherCaKey );
	mbedtls_pk_init( &p.serverKey );
	p.ok = mbedtls_ctr_drbg_seed( &p.random, mbedtls_entropy_func, &p.entropy, NULL, 0 ) == 0
		&& makeKey( p.caKey, p.random ) && makeKey( p.otherCaKey, p.random ) && makeKey( p.serverKey, p.random );
	if (p.ok)
	{
		// the other CA has the same name and only another key: refused on the signature alone
		p.caPem = makeCertificate( p.caKey, TEST_CA_NAME, p.caKey, TEST_CA_NAME, 1, true, p.random );
		p.otherCaPem = makeCertificate( p.otherCaKey, TEST_CA_NAME, p.otherCaKey, TEST_CA_NAME, 1, true, p.random );
		p.serverPem = makeCertificate( p.serverKey, "CN=127.0.0.1", p.caKey, TEST_CA_NAME, 2, false, p.random );
		p.ok = !p.caPem.empty() && !p.otherCaPem.empty() && !p.serverPem.empty();
	}
	return p;
}

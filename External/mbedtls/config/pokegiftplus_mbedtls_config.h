/*
 * Mbed TLS 2.28 configuration for PokeGiftPlus (Core/Tls).
 *
 * Only what a Nintendo DS needs: an SSL 3.0 server with RSA key exchange and RC4-SHA / RC4-MD5,
 * X.509 parsing, PKCS#1/PKCS#8 keys, and the PKCS#12 / PKCS#5 pieces used to read the Wii's .p12.
 * The SSL client is compiled too, only so the tests can run real handshakes in-process.
 *
 * Selected with -DMBEDTLS_CONFIG_FILE="pokegiftplus_mbedtls_config.h" (see External/mbedtls/CMakeLists.txt).
 */
#ifndef POKEGIFTPLUS_MBEDTLS_CONFIG_H
#define POKEGIFTPLUS_MBEDTLS_CONFIG_H

/* System support */
#define MBEDTLS_HAVE_ASM
#define MBEDTLS_HAVE_TIME
#define MBEDTLS_HAVE_TIME_DATE
#define MBEDTLS_PLATFORM_C

/* Threading: one ServerContext (RSA key, blinding values) shared by sessions on several threads.
 * The mutex functions are std::mutex based, installed by Core/Tls (TlsThreading.cpp). */
#define MBEDTLS_THREADING_C
#define MBEDTLS_THREADING_ALT

/* Protocol: SSL 3.0 only, RSA key exchange, RC4 cipher suites */
#define MBEDTLS_SSL_PROTO_SSL3
#define MBEDTLS_KEY_EXCHANGE_RSA_ENABLED
#define MBEDTLS_SSL_SRV_SUPPORT_SSLV2_CLIENT_HELLO
/* Pick the client's first RC4 suite, as v1 did (stunnel left OpenSSL at client preference). */
#define MBEDTLS_SSL_SRV_RESPECT_CLIENT_PREFERENCE
#define MBEDTLS_SSL_SERVER_NAME_INDICATION
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_SRV_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_MAX_CONTENT_LEN 16384
/* MBEDTLS_REMOVE_ARC4_CIPHERSUITES deliberately not defined: RC4 is the only thing the DS speaks. */

/* Crypto */
#define MBEDTLS_AES_C          /* PBES2 (AES-CBC) p12 files written by OpenSSL 3 */
#define MBEDTLS_ARC4_C
#define MBEDTLS_DES_C          /* 3DES key bag of the Wii p12 */
#define MBEDTLS_CIPHER_C
#define MBEDTLS_CIPHER_MODE_CBC
#define MBEDTLS_MD_C
#define MBEDTLS_MD5_C
#define MBEDTLS_SHA1_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA512_C
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_RSA_C
#define MBEDTLS_GENPRIME
#define MBEDTLS_PKCS1_V15
#define MBEDTLS_PKCS5_C
#define MBEDTLS_PKCS12_C

/* Encoding, keys, certificates */
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_BASE64_C
#define MBEDTLS_OID_C
#define MBEDTLS_PEM_PARSE_C
#define MBEDTLS_PEM_WRITE_C
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_PK_WRITE_C
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_ERROR_C

#include "mbedtls/check_config.h"

#endif /* POKEGIFTPLUS_MBEDTLS_CONFIG_H */

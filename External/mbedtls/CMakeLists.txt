# Mbed TLS 2.28.10 (Apache-2.0 OR GPL-2.0-or-later), vendored subset for Core/Tls.
# Upstream: https://github.com/Mbed-TLS/mbedtls/releases/tag/v2.28.10 (sources unchanged).
# Configuration: config/pokegiftplus_mbedtls_config.h. See Core/Tls/README.md for why this version.
cmake_minimum_required(VERSION 3.25)

add_library(pgp_mbedtls STATIC
    library/aes.c
    library/arc4.c
    library/asn1parse.c
    library/asn1write.c
    library/base64.c
    library/bignum.c
    library/cipher.c
    library/cipher_wrap.c
    library/constant_time.c
    library/des.c
    library/error.c
    library/md.c
    library/md5.c
    library/oid.c
    library/pem.c
    library/pk.c
    library/pk_wrap.c
    library/pkcs12.c
    library/pkcs5.c
    library/pkparse.c
    library/pkwrite.c
    library/platform.c
    library/platform_util.c
    library/rsa.c
    library/rsa_internal.c
    library/sha1.c
    library/sha256.c
    library/sha512.c
    library/ssl_ciphersuites.c
    library/ssl_cli.c
    library/ssl_msg.c
    library/ssl_srv.c
    library/ssl_tls.c
    library/threading.c
    library/x509.c
    library/x509_crt.c
)
target_include_directories(pgp_mbedtls SYSTEM PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/config)
target_compile_definitions(pgp_mbedtls PUBLIC MBEDTLS_CONFIG_FILE="pokegiftplus_mbedtls_config.h")
set_target_properties(pgp_mbedtls PROPERTIES C_STANDARD 99 POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(pgp_mbedtls PRIVATE /W0)
else()
    target_compile_options(pgp_mbedtls PRIVATE -w)
endif()

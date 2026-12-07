add_executable(tls_tests
    main.cpp
    Harness.hpp
    Fixtures.cpp
    Fixtures.hpp
    DsClient.cpp
    DsClient.hpp
    Clients.cpp
    Clients.hpp
    test_crypto.cpp
    test_pkcs12.cpp
    test_creds.cpp
    test_handshake.cpp
    test_robustness.cpp
)
target_link_libraries(tls_tests PRIVATE PokeGiftPlusTls pgp_mbedtls)
find_package(Threads REQUIRED)
target_link_libraries(tls_tests PRIVATE Threads::Threads)
if(NOT MSVC)
    target_compile_options(tls_tests PRIVATE -Wall -Wextra)
endif()

add_test(NAME tls_tests COMMAND tls_tests)

# p12 files written by the OpenSSL CLI (legacy RC2-40/3DES like the Wii's, and OpenSSL's default), made at test
# time in the build tree. Skipped cleanly when no openssl is installed.
find_program(POKEGIFTPLUS_OPENSSL openssl)
if(POKEGIFTPLUS_OPENSSL)
    set(_p12dir ${CMAKE_CURRENT_BINARY_DIR}/p12)
    add_test(NAME tls_make_test_p12
             COMMAND ${CMAKE_COMMAND} -DOPENSSL=${POKEGIFTPLUS_OPENSSL} -DOUT=${_p12dir}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/make_test_p12.cmake)
    set_tests_properties(tls_make_test_p12 PROPERTIES FIXTURES_SETUP tls_p12)
    add_test(NAME tls_openssl_p12 COMMAND tls_tests import_p12_written_by_openssl)
    set_tests_properties(tls_openssl_p12 PROPERTIES FIXTURES_REQUIRED tls_p12
                         ENVIRONMENT POKEGIFTPLUS_TLS_P12_DIR=${_p12dir})
endif()

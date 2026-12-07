# Core/Tls: SSL 3.0 server for the DS, PKCS#12 import, server certificate generation. Plain C++20, no Qt.
# Builds on its own (cmake -S Core/Tls -B build-tls) or from the top level with add_subdirectory(Core/Tls).
cmake_minimum_required(VERSION 3.25)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(PokeGiftPlusTls LANGUAGES C CXX)
    set(CMAKE_CXX_STANDARD 20)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    enable_testing()
    set(_tls_standalone ON)
else()
    set(_tls_standalone OFF)
endif()

option(POKEGIFTPLUS_TLS_TESTS "Build the Core/Tls tests and tools" ${_tls_standalone})
option(POKEGIFTPLUS_TLS_SANITIZE "Build Core/Tls, Mbed TLS and the tests with ASan + UBSan" OFF)

if(POKEGIFTPLUS_TLS_SANITIZE AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=undefined)
    add_link_options(-fsanitize=address,undefined)
endif()

if(NOT TARGET pgp_mbedtls)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../../External/mbedtls ${CMAKE_CURRENT_BINARY_DIR}/mbedtls)
endif()

add_library(PokeGiftPlusTls STATIC
    Tls.hpp
    TlsInternal.hpp
    Pkcs12.cpp
    Rc2.cpp
    Server.cpp
    ServerCreds.cpp
    Util.cpp
)
# Both `#include "Tls.hpp"` and `#include <Core/Tls/Tls.hpp>` (the repository root) work for users of the library.
target_include_directories(PokeGiftPlusTls PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../..)
target_compile_features(PokeGiftPlusTls PUBLIC cxx_std_20)
target_link_libraries(PokeGiftPlusTls PRIVATE pgp_mbedtls)
if(WIN32)
    target_link_libraries(PokeGiftPlusTls PRIVATE bcrypt)
endif()
if(MSVC)
    target_compile_options(PokeGiftPlusTls PRIVATE /W4 /permissive-)
else()
    target_compile_options(PokeGiftPlusTls PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wno-sign-conversion)
endif()

if(POKEGIFTPLUS_TLS_TESTS)
    add_subdirectory(tests)
    add_subdirectory(tools)
endif()

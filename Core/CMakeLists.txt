project(PokeGiftPlusCore)

# TLS (SSLv3 RC4 server, PKCS#12 import): the real library lives in Core/Tls (plain C++, no Qt).
# Until it is in this tree, a stub with the same header (Core/TlsStub/include/Core/Tls/Tls.hpp) is built instead:
# certificates can't be imported and HTTPS connections fail with a plain reason, everything else works.
# Both define the target PokeGiftPlusTls.
if (EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/Tls/CMakeLists.txt)
    add_subdirectory(Tls)
    set(POKEGIFTPLUS_TLS_STUB OFF PARENT_SCOPE)
else ()
    message(STATUS "PokeGiftPlus: Core/Tls not found, building with the TLS stub (no HTTPS)")
    add_subdirectory(TlsStub)
    set(POKEGIFTPLUS_TLS_STUB ON PARENT_SCOPE)
endif ()

# Event, Wfc and Util are plain C++ (no Qt): file formats and the DS-facing protocol as pure functions.
add_library(PokeGiftPlusProtocol STATIC
    Event/Formats.cpp
    Event/Formats.hpp
    Event/G4Text.cpp
    Event/G4Text.hpp
    Event/GameCodes.cpp
    Event/GameCodes.hpp
    Event/Species.cpp
    Event/Species.hpp
    Event/Zip.cpp
    Event/Zip.hpp
    Util/Base64.cpp
    Util/Md5.cpp
    Util/Md5.hpp
    Util/Base64.hpp
    Util/Bytes.hpp
    Util/Sha1.cpp
    Util/Sha1.hpp
    Wfc/Dls1.cpp
    Wfc/GameSpy.cpp
    Wfc/GameSpy.hpp
    Wfc/Dls1.hpp
    Wfc/Handler.cpp
    Wfc/Handler.hpp
    Wfc/Nintendo.cpp
    Wfc/Nintendo.hpp
    Net/Dns.cpp
    Net/Dns.hpp
)
target_link_libraries(PokeGiftPlusProtocol PUBLIC PokeGiftPlusIncludes)

# Net (sockets, sessions) and the event library on disk use Qt Core / Network.
find_package(Qt6 REQUIRED COMPONENTS Core Network)
add_library(PokeGiftPlusCore STATIC
    Event/Library.cpp
    Event/Library.hpp
    Net/BindError.cpp
    Net/BindError.hpp
    Net/DnsServer.cpp
    Net/GameSpyServer.cpp
    Net/GameSpyServer.hpp
    Net/DnsServer.hpp
    Net/HttpServer.cpp
    Net/HttpServer.hpp
    Net/Interfaces.cpp
    Net/Profiles.cpp
    Net/Profiles.hpp
    Net/Interfaces.hpp
    Net/Server.cpp
    Net/Server.hpp
    Net/Session.cpp
    Net/Session.hpp
    Net/Certificates.cpp
    Net/Certificates.hpp
)
target_link_libraries(PokeGiftPlusCore PUBLIC PokeGiftPlusProtocol PokeGiftPlusTls Qt6::Core Qt6::Network)

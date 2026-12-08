# Stand-in for Core/Tls while it is developed on its own branch: same header, same target name.
add_library(PokeGiftPlusTls STATIC
    TlsStub.cpp
    include/Core/Tls/Tls.hpp
)
# The stub's header must win over the (absent) Core/Tls, so its include dir comes first.
target_include_directories(PokeGiftPlusTls BEFORE PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(PokeGiftPlusTls PUBLIC POKEGIFTPLUS_TLS_STUB=1)
target_link_libraries(PokeGiftPlusTls PUBLIC PokeGiftPlusIncludes)

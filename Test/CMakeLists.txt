project(PokeGiftPlusTest)

find_package(Qt6 COMPONENTS Core Network Test Widgets REQUIRED)
qt_standard_project_setup()

qt_add_executable(PokeGiftPlusTest
    main.cpp
    Helpers.hpp
    ProtocolTest.cpp
    ProtocolTest.hpp
    LibraryTest.cpp
    LibraryTest.hpp
    NetTest.cpp
    NetTest.hpp
    FormTest.cpp
    FormTest.hpp
    GameSpyTest.cpp
    GameSpyTest.hpp
    ReplayTest.cpp
    ReplayTest.hpp
)

# Test/Vectors: language-neutral vectors from the Python reference (NDS-mystery-gift tests/vectors, synthetic events
# only), plus v1_gen4.json (Tools/v1_golden.py), zip.json (Tools/zip_vector.py).
target_compile_definitions(PokeGiftPlusTest PRIVATE VECTORS_DIR="${CMAKE_CURRENT_SOURCE_DIR}/Vectors")
target_link_libraries(PokeGiftPlusTest PRIVATE PokeGiftPlusCore PokeGiftPlusForm Qt6::Core Qt6::Network Qt6::Test Qt6::Widgets)

add_test(NAME PokeGiftPlusTest COMMAND PokeGiftPlusTest)
set_tests_properties(PokeGiftPlusTest PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

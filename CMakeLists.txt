cmake_minimum_required(VERSION 3.25)

project(PokeGiftPlus VERSION 0.1.1 LANGUAGES C CXX)

option(TEST "Build tests" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sources are UTF-8 ("Pokémon", "✓", "→" in string literals): MSVC otherwise reads them in the system code page.
add_compile_options("$<$<C_COMPILER_ID:MSVC>:/utf-8>" "$<$<CXX_COMPILER_ID:MSVC>:/utf-8>")

# Same layout as PokeFinder / PokeTimerPlus: Core, Form (Qt Widgets), Test, main.cpp.
add_library(PokeGiftPlusIncludes INTERFACE)
target_include_directories(PokeGiftPlusIncludes INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets Network)
qt_standard_project_setup()

# The Poke*Plus look (palette, frame, components): git submodule, pinned.
add_subdirectory(External/PokePlusUi)
add_subdirectory(Core)
if (TEST)
    enable_testing()
    add_subdirectory(Test)
endif ()
add_subdirectory(Form)

qt_add_executable(PokeGiftPlus WIN32 MACOSX_BUNDLE main.cpp Headless.cpp Headless.hpp)

# App icon (same pipeline as PokeFinderPlus / PokeTimerPlus): .ico in the Windows .exe, .icns in the macOS bundle.
# The window icon comes from the PNGs in Form/Images/Icon (Qt resources, see Form/CMakeLists.txt).
target_sources(PokeGiftPlus PRIVATE
    "$<$<PLATFORM_ID:Windows>:${CMAKE_CURRENT_SOURCE_DIR}/appicon.rc>"
    "$<$<PLATFORM_ID:Darwin>:${CMAKE_CURRENT_SOURCE_DIR}/pokegiftplus.icns>"
)
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/pokegiftplus.icns PROPERTIES
    MACOSX_PACKAGE_LOCATION "Resources"
)

set_target_properties(PokeGiftPlus PROPERTIES
    MACOSX_BUNDLE_ICON_FILE pokegiftplus.icns
    MACOSX_BUNDLE_BUNDLE_NAME PokeGiftPlus
    MACOSX_BUNDLE_GUI_IDENTIFIER io.github.vict0rious7.pokegiftplus
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
)
target_include_directories(PokeGiftPlus PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/Form)
target_link_libraries(PokeGiftPlus PRIVATE PokeGiftPlusForm Qt6::Widgets)

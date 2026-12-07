project(PokeGiftPlusForm)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

configure_file(AppVersion.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/AppVersion.hpp)

add_library(PokeGiftPlusForm STATIC
    AppContext.cpp
    AppContext.hpp
    CertificatePage.cpp
    CertificatePage.hpp
    ChoosePage.cpp
    ChoosePage.hpp
    ConnectPage.cpp
    ConnectPage.hpp
    Diagnosis.cpp
    Diagnosis.hpp
    EventsPage.cpp
    EventsPage.hpp
    LivePage.cpp
    LivePage.hpp
    MainWindow.cpp
    MainWindow.hpp
    SettingsDialog.cpp
    SettingsDialog.hpp
    Widgets.cpp
    Widgets.hpp
)

qt_add_resources(PokeGiftPlusForm icons
    PREFIX /icons
    BASE Images/Icon
    FILES
        Images/Icon/pokegiftplus_16x16.png
        Images/Icon/pokegiftplus_24x24.png
        Images/Icon/pokegiftplus_32x32.png
        Images/Icon/pokegiftplus_48x48.png
        Images/Icon/pokegiftplus_256x256.png
)

target_include_directories(PokeGiftPlusForm PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(PokeGiftPlusForm PUBLIC PokeGiftPlusCore Qt6::Widgets Qt6::Network)

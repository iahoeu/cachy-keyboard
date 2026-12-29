cmake_minimum_required(VERSION 3.24)
project(CachyKeyboard VERSION 0.1.0 LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Xml)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon>=1.9 xkbregistry)

add_library(cachy-keymap src/keymap.cpp src/userlayout.cpp)
target_compile_features(cachy-keymap PUBLIC cxx_std_20)
target_link_libraries(cachy-keymap PUBLIC Qt6::Core Qt6::Xml PkgConfig::XKB)

add_executable(cachy-keyboard src/main.cpp)
target_link_libraries(cachy-keyboard PRIVATE cachy-keymap Qt6::Widgets Qt6::DBus)
install(TARGETS cachy-keyboard RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
    add_executable(keymap-test tests/keymap-test.cpp)
    target_link_libraries(keymap-test PRIVATE cachy-keymap)
    add_test(NAME keymap COMMAND keymap-test)
    add_test(NAME editor COMMAND cachy-keyboard --smoke-test -platform offscreen)
endif()

option(CACHY_APPIMAGE "Stage Qt libraries needed by the AppImage" OFF)
if(CACHY_APPIMAGE)
    find_package(Qt6 6.8 REQUIRED COMPONENTS WaylandClient)
    install(IMPORTED_RUNTIME_ARTIFACTS
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::DBus Qt6::Xml Qt6::WaylandClient
        LIBRARY DESTINATION lib)
    install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QWaylandIntegrationPlugin
        LIBRARY DESTINATION plugins/platforms)
    install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QWaylandXdgShellIntegrationPlugin
        LIBRARY DESTINATION plugins/wayland-shell-integration)
    install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QWaylandBradientDecorationPlugin
        LIBRARY DESTINATION plugins/wayland-decoration-client)
    install(FILES packaging/qt.conf DESTINATION bin)
endif()

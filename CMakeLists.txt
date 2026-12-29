cmake_minimum_required(VERSION 3.24)
project(CachyKeyboard VERSION 0.1.1 LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Xml)
find_package(KF6Config REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XKB REQUIRED IMPORTED_TARGET xkbcommon>=1.9 xkbregistry)

add_library(cachy-keymap src/keymap.cpp src/userlayout.cpp src/composerules.cpp)
target_compile_features(cachy-keymap PUBLIC cxx_std_20)
target_link_libraries(cachy-keymap PUBLIC Qt6::Core Qt6::Xml PkgConfig::XKB)

add_library(cachy-plasma src/plasmalayout.cpp)
target_link_libraries(cachy-plasma PUBLIC cachy-keymap Qt6::DBus KF6::ConfigCore)

add_executable(cachy-keyboard src/main.cpp)
target_link_libraries(cachy-keyboard PRIVATE cachy-plasma Qt6::Widgets)
install(TARGETS cachy-keyboard RUNTIME DESTINATION bin)
install(FILES packaging/cachy-keyboard.desktop DESTINATION share/applications)
install(FILES packaging/cachy-keyboard.png DESTINATION share/icons/hicolor/256x256/apps)
install(FILES LICENSE DESTINATION share/licenses/cachy-keyboard)

include(CTest)
if(BUILD_TESTING)
    add_executable(keymap-test tests/keymap-test.cpp)
    target_link_libraries(keymap-test PRIVATE cachy-keymap)
    add_test(NAME keymap COMMAND keymap-test)
    add_executable(compose-test tests/compose-test.cpp)
    target_link_libraries(compose-test PRIVATE cachy-keymap)
    add_test(NAME compose COMMAND compose-test)
    add_test(NAME editor COMMAND cachy-keyboard --smoke-test -platform offscreen)
endif()

option(CACHY_APPIMAGE "Stage Qt libraries needed by the AppImage" OFF)
if(CACHY_APPIMAGE)
    find_package(Qt6 6.8 REQUIRED COMPONENTS WaylandClient)
    install(IMPORTED_RUNTIME_ARTIFACTS
        Qt6::Core Qt6::Gui Qt6::Widgets Qt6::DBus Qt6::Xml Qt6::WaylandClient KF6::ConfigCore
        LIBRARY DESTINATION lib)
    install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QWaylandIntegrationPlugin
        LIBRARY DESTINATION plugins/platforms)
    install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QWaylandXdgShellIntegrationPlugin
        LIBRARY DESTINATION plugins/wayland-shell-integration)
    install(IMPORTED_RUNTIME_ARTIFACTS Qt6::QWaylandBradientDecorationPlugin
        LIBRARY DESTINATION plugins/wayland-decoration-client)
    install(FILES packaging/qt.conf DESTINATION bin)
endif()

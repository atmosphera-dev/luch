# Standalone blur-sync integration probe — configured on its own
# (cmake -S tests/blur-sync -B build-blur-sync), NOT part of the root
# build. It compiles the PRODUCTION src/linux/backgroundeffect.cpp from the
# enclosing source tree so baseline and patched trees are compared with
# an identical fixture. See ~/Documents/luch/plans/blur-frame-synchronization.
cmake_minimum_required(VERSION 3.21)

project(luch-blur-sync-probe LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick WaylandClient
                                            WaylandScannerTools)
if(NOT TARGET Qt6::GuiPrivate)
    find_package(Qt6 6.5 REQUIRED COMPONENTS GuiPrivate)
endif()
find_package(LayerShellQt REQUIRED)
find_package(WaylandScanner REQUIRED)
find_path(WAYLAND_PROTOCOLS_BGFX_PATH
          staging/ext-background-effect/ext-background-effect-v1.xml
          PATHS /usr/share/wayland-protocols
          REQUIRED)

# The production tree this probe belongs to (tests/blur-sync -> root).
get_filename_component(LUCH_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

qt_add_executable(blur-sync-probe
    main.cpp
    ${LUCH_ROOT}/src/core/backdrop.h
    ${LUCH_ROOT}/src/linux/backgroundeffect.cpp
    ${LUCH_ROOT}/src/linux/backgroundeffect.h
)

qt6_generate_wayland_protocol_client_sources(blur-sync-probe
    FILES ${WAYLAND_PROTOCOLS_BGFX_PATH}/staging/ext-background-effect/ext-background-effect-v1.xml
)

target_include_directories(blur-sync-probe PRIVATE
    ${LUCH_ROOT}/src/core ${LUCH_ROOT}/src/linux ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(blur-sync-probe PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::Quick
    Qt6::WaylandClient
    LayerShellQt::Interface
)

cmake_minimum_required(VERSION 3.21)

if(CMAKE_HOST_APPLE AND NOT DEFINED CMAKE_OSX_DEPLOYMENT_TARGET)
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.4" CACHE STRING "Minimum macOS version")
endif()

project(Luch VERSION 0.3.2 LANGUAGES C CXX)

include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

set(LUCH_QT_VERSION 6.5)
if(APPLE)
    set(LUCH_QT_VERSION 6.6) # QEvent::DevicePixelRatioChange
endif()
find_package(Qt6 ${LUCH_QT_VERSION} REQUIRED COMPONENTS Core Gui Network Quick Widgets)

qt_add_executable(luch
    src/core/atomicjson.cpp
    src/core/atomicjson.h
    src/core/augmentationpipeline.cpp
    src/core/augmentationpipeline.h
    src/core/backdrop.h
    src/core/browserregistry.cpp
    src/core/browserregistry.h
    src/core/channel.h
    src/core/config.cpp
    src/core/config.h
    src/core/delivery.h
    src/core/desktopwatch.h
    src/core/emptyfocustoken.h
    src/core/focusloss.h
    src/core/focustoken.h
    src/core/launcher.cpp
    src/core/launcher.h
    src/core/launcherbackend.cpp
    src/core/launcherbackend.h
    src/core/launchrequest.cpp
    src/core/launchrequest.h
    src/core/main.cpp
    src/core/networksandbox.h
    src/core/openrequests.cpp
    src/core/openrequests.h
    src/core/pickerprocess.cpp
    src/core/pickerprocess.h
    src/core/pickersession.cpp
    src/core/pickersession.h
    src/core/pickerwindow.cpp
    src/core/pickerwindow.h
    src/core/platform.h
    src/core/queue.cpp
    src/core/queue.h
    src/core/runtimepaths.h
    src/core/settings.cpp
    src/core/settings.h
    src/core/settingswindow.cpp
    src/core/settingswindow.h
    src/core/settingtoggle.cpp
    src/core/settingtoggle.h
    src/core/singleinstance.cpp
    src/core/singleinstance.h
    src/core/startmode.cpp
    src/core/startmode.h
    src/core/storage.h
    src/core/target.cpp
    src/core/target.h
    src/core/transport.h
    src/core/tray.cpp
    src/core/tray.h
    src/core/traylock.cpp
    src/core/traylock.h
    src/core/traymenu.cpp
    src/core/traymenu.h
    src/core/urltools.cpp
    src/core/urltools.h
    src/core/worker/inetworker.cpp
    src/core/worker/inetworker.h
    src/core/worker/offlineworker.cpp
    src/core/worker/offlineworker.h
    src/core/worker/workerrunner.h
)

# What Linux and macOS share.
if(UNIX)
    target_sources(luch PRIVATE
        src/posix/channel_posix.cpp
        src/posix/commandline_posix.cpp
        src/posix/pickerprocess_posix.cpp
        src/posix/runtimepaths_posix.cpp
        src/posix/storage_posix.cpp)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 6.5 REQUIRED COMPONENTS DBus WaylandClient
                                                WaylandScannerTools)
    if(NOT TARGET Qt6::GuiPrivate)
        find_package(Qt6 6.5 REQUIRED COMPONENTS GuiPrivate)
    endif()
    find_package(LayerShellQt REQUIRED)
    find_package(WaylandScanner REQUIRED)
    # seccomp network sandbox for the offline plugin worker.
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SECCOMP REQUIRED IMPORTED_TARGET libseccomp)
    find_path(WAYLAND_PROTOCOLS_PATH
              staging/xdg-activation/xdg-activation-v1.xml
              PATHS /usr/share/wayland-protocols
              REQUIRED)
    find_path(WAYLAND_PROTOCOLS_BGFX_PATH
              staging/ext-background-effect/ext-background-effect-v1.xml
              PATHS /usr/share/wayland-protocols
              REQUIRED)
    # Qt's QML import machinery expects the module's qmldir linktarget name.
    find_package(xdgiconqml REQUIRED)
    if(TARGET xdgiconqml::xdgiconqml AND NOT TARGET xdgiconqmlplugin)
        add_library(xdgiconqmlplugin ALIAS xdgiconqml::xdgiconqml)
    endif()

    target_sources(luch PRIVATE
        src/linux/backgroundeffect.cpp
        src/linux/backgroundeffect.h
        src/linux/browserregistry_linux.cpp
        src/linux/chromiumsocket.cpp
        src/linux/chromiumsocket.h
        src/linux/chromiumtransport.cpp
        src/linux/chromiumtransport.h
        src/linux/dbustransport.cpp
        src/linux/dbustransport.h
        src/linux/launcher_linux.cpp
        src/linux/launchroute.cpp
        src/linux/launchroute.h
        src/linux/networksandbox_linux.cpp
        src/linux/pickerwindow_linux.cpp
        src/linux/platform_linux.cpp
        src/linux/setdefault_linux.h
        src/linux/settingswindow_linux.cpp
        src/linux/singleinstance_dbus.cpp
        src/linux/transport_linux.cpp
        src/linux/transport_linux.h
        src/linux/tray_linux.cpp
        src/linux/xdgactivation.cpp
        src/linux/xdgactivation.h
    )
    qt6_generate_wayland_protocol_client_sources(luch
        FILES ${WAYLAND_PROTOCOLS_PATH}/staging/xdg-activation/xdg-activation-v1.xml
              ${WAYLAND_PROTOCOLS_BGFX_PATH}/staging/ext-background-effect/ext-background-effect-v1.xml
    )
    target_compile_definitions(luch PRIVATE
        LUCH_INSTALLED_PLUGINS_DIR="${CMAKE_INSTALL_FULL_LIBDIR}/luch/plugins")
    target_link_libraries(luch PRIVATE
        Qt6::DBus
        Qt6::GuiPrivate
        Qt6::WaylandClient
        LayerShellQt::Interface
        PkgConfig::SECCOMP
    )
    set(luch_icon_resolver ui/XdgIconResolver.qml)
elseif(APPLE)
    enable_language(OBJCXX)
    find_library(APPKIT_FRAMEWORK AppKit REQUIRED)
    find_library(COREGRAPHICS_FRAMEWORK CoreGraphics REQUIRED)
    set_target_properties(luch PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME Luch
        OBJCXX_STANDARD 20
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/src/mac/Info.plist.in")
    target_sources(luch PRIVATE
        src/mac/backdrop_mac.mm
        src/mac/browserregistry_mac.mm
        src/mac/bundleiconprovider.mm
        src/mac/defaultbrowserentry_mac.cpp
        src/mac/launcher_mac.mm
        src/mac/networksandbox_mac.cpp
        src/mac/openrequests_mac.mm
        src/mac/pickerwindow_mac.mm
        src/mac/platform_mac.cpp
        src/mac/setdefault_mac.mm
        src/mac/settingswindow_mac.mm
        src/mac/singleinstance_mac.cpp
        src/mac/tray_mac.cpp)
    target_link_libraries(luch PRIVATE "${APPKIT_FRAMEWORK}" "${COREGRAPHICS_FRAMEWORK}")
    qt_add_resources(luch "mac-tray" PREFIX "/Luch"
        FILES assets/luch-tray-18.png assets/luch-tray-36.png)
    set(luch_icon_resolver ui/AppIconResolver.qml)
else()
    message(FATAL_ERROR "Luch supports Linux and macOS")
endif()

qt_add_qml_module(luch
    URI Luch
    VERSION 1.0
    QML_FILES
        ui/BrowserDelegate.qml
        ui/BrowserIcon.qml
        ui/DissectionPanel.qml
        ui/IconResolver.qml
        ui/LightsStrip.qml
        ui/Main.qml
        ui/PickerMetrics.qml
        ui/PickerSurface.qml
        ui/QueueChrome.qml
        ui/SettingsWindow.qml
        ui/TargetFooter.qml
        ui/VariantPills.qml
        ${luch_icon_resolver}
        ui/decompose.js
        ui/silhouette.js
    RESOURCES
        assets/fonts/Inter-Regular.ttf
        assets/fonts/Inter-Medium.ttf
        assets/fonts/Inter-SemiBold.ttf
        assets/fonts/JetBrainsMono-Regular.ttf
        assets/fonts/JetBrainsMono-Medium.ttf
        assets/fonts/Luch.ttf
)

target_include_directories(luch PRIVATE src src/core ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(luch PRIVATE LUCH_VERSION="${PROJECT_VERSION}")
target_link_libraries(luch PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Quick
    Qt6::Widgets
    luch-urlclean-engine
)

# URL-cleaning engine (QtCore-only): shared by the urlclean plugin and
# linkable by future plugins; PIC because plugins are MODULE libraries.
add_library(luch-urlclean-engine STATIC
    src/core/effectivetld.cpp
    src/core/effectivetld.h
    src/core/listsdir.cpp
    src/core/listsdir.h
    src/core/urlcleaner.cpp
    src/core/urlcleaner.h
)
set_target_properties(luch-urlclean-engine PROPERTIES
    POSITION_INDEPENDENT_CODE ON)
target_include_directories(luch-urlclean-engine PUBLIC src/core)
if(APPLE)
    target_sources(luch-urlclean-engine PRIVATE src/mac/listsdir_mac.cpp)
else()
    target_sources(luch-urlclean-engine PRIVATE src/linux/listsdir_linux.cpp)
    set(LUCH_INSTALLED_LISTS_DIR "${CMAKE_INSTALL_FULL_DATADIR}/luch/lists")
    target_compile_definitions(luch-urlclean-engine PRIVATE
        LUCH_INSTALLED_LISTS_DIR="${LUCH_INSTALLED_LISTS_DIR}")
endif()
target_link_libraries(luch-urlclean-engine PUBLIC Qt6::Core)

# Stage plugins over the URL-cleaning engine: each calls one stage of
# luch-urlclean-engine and ships as a runtime-loadable .so and JSON manifest.
add_library(luch-plugin-debounce MODULE
    src/plugins/debounce/debounceplugin.cpp
    src/plugins/debounce/debounceplugin.h
)
set_target_properties(luch-plugin-debounce PROPERTIES
    PREFIX "" OUTPUT_NAME "debounce")
target_include_directories(luch-plugin-debounce PRIVATE src/pluginapi)
target_link_libraries(luch-plugin-debounce PRIVATE
    luch-urlclean-engine Qt6::Core)

add_library(luch-plugin-brave-clean-url MODULE
    src/plugins/brave-clean-url/bravecleanurlplugin.cpp
    src/plugins/brave-clean-url/bravecleanurlplugin.h
)
set_target_properties(luch-plugin-brave-clean-url PROPERTIES
    PREFIX "" OUTPUT_NAME "brave-clean-url")
target_include_directories(luch-plugin-brave-clean-url PRIVATE
    src/pluginapi)
target_link_libraries(luch-plugin-brave-clean-url PRIVATE
    luch-urlclean-engine Qt6::Core)

if(APPLE)
    function(luch_bundle_resources location)
        set_source_files_properties(${ARGN} PROPERTIES MACOSX_PACKAGE_LOCATION "${location}")
        target_sources(luch PRIVATE ${ARGN})
    endfunction()

    luch_bundle_resources(Resources assets/luch.icns)
    luch_bundle_resources(Resources/licenses
        LICENSE
        assets/fonts/MIT-Tabler.txt
        assets/fonts/OFL-Inter.txt
        assets/fonts/OFL-JetBrainsMono.txt)
    luch_bundle_resources(Resources/lists
        assets/lists/clean-urls.json
        assets/lists/debounce.json
        assets/lists/public_suffix_list.dat
        assets/lists/query-filter.json)

    function(luch_bundle_plugin id manifest)
        set(sidecar "${CMAKE_CURRENT_BINARY_DIR}/plugin-manifests/${id}.json")
        configure_file("${manifest}" "${sidecar}" COPYONLY)
        luch_bundle_resources(Resources/plugins "${sidecar}")
        set_target_properties(luch-plugin-${id} PROPERTIES
            SUFFIX ".so"
            LIBRARY_OUTPUT_DIRECTORY "$<TARGET_BUNDLE_CONTENT_DIR:luch>/PlugIns/luch")
        add_dependencies(luch luch-plugin-${id})
    endfunction()

    luch_bundle_plugin(debounce src/plugins/debounce/debounceplugin.json)
    luch_bundle_plugin(brave-clean-url src/plugins/brave-clean-url/bravecleanurlplugin.json)
    install(TARGETS luch BUNDLE DESTINATION ".")
else()
install(TARGETS luch RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(DIRECTORY assets/lists/
        DESTINATION "${CMAKE_INSTALL_DATADIR}/luch/lists")
install(FILES contrib/niri/luch-picker.kdl
        DESTINATION "${CMAKE_INSTALL_DATADIR}/luch/niri/")
install(FILES LICENSE
              assets/fonts/MIT-Tabler.txt
              assets/fonts/OFL-Inter.txt
              assets/fonts/OFL-JetBrainsMono.txt
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/luch")
install(FILES src/pluginapi/luchaugmenter.h
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/luch")
install(TARGETS luch-plugin-debounce luch-plugin-brave-clean-url
        LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}/luch/plugins")
install(FILES src/plugins/debounce/debounceplugin.json
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/luch/plugins"
        RENAME debounce.json)
install(FILES src/plugins/brave-clean-url/bravecleanurlplugin.json
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/luch/plugins"
        RENAME brave-clean-url.json)
install(FILES luch.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES assets/luch.svg
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")
foreach(luch_icon_size 256 128 64 48 32)
    install(FILES "assets/luch-${luch_icon_size}.png"
            DESTINATION
                "${CMAKE_INSTALL_DATADIR}/icons/hicolor/${luch_icon_size}x${luch_icon_size}/apps"
            RENAME luch.png)
endforeach()
endif()

# Verification plugins and regressions: built, never installed.
include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS QuickTest Test)
    add_subdirectory(tests)
endif()

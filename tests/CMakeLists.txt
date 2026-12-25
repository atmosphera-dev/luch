# Verification plugins — built but never installed. Each exercises one
# contract: socket-probe proves the offline sandbox; delay-unwrap
# proves the async contract (picker before slices, late patchSlice).
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
add_library(test-plugin-socket-probe MODULE
    plugins/socket-probe/socketprobeplugin.cpp
    plugins/socket-probe/socketprobeplugin.h
)
set_target_properties(test-plugin-socket-probe PROPERTIES
    PREFIX "" OUTPUT_NAME "socket-probe")
target_include_directories(test-plugin-socket-probe PRIVATE
    ${CMAKE_SOURCE_DIR}/src/pluginapi)
target_link_libraries(test-plugin-socket-probe PRIVATE Qt6::Core)
endif()

add_library(test-plugin-delay-unwrap MODULE
    plugins/delay-unwrap/delayunwrapplugin.cpp
    plugins/delay-unwrap/delayunwrapplugin.h
)
set_target_properties(test-plugin-delay-unwrap PROPERTIES
    PREFIX "" OUTPUT_NAME "delay-unwrap")
target_include_directories(test-plugin-delay-unwrap PRIVATE
    ${CMAKE_SOURCE_DIR}/src/pluginapi)
target_link_libraries(test-plugin-delay-unwrap PRIVATE Qt6::Core)

add_library(test-plugin-verdict-detect MODULE
    plugins/verdict-detect/verdictdetectplugin.cpp
    plugins/verdict-detect/verdictdetectplugin.h
)
set_target_properties(test-plugin-verdict-detect PROPERTIES
    PREFIX "" OUTPUT_NAME "verdict-detect")
target_include_directories(test-plugin-verdict-detect PRIVATE
    ${CMAKE_SOURCE_DIR}/src/pluginapi)
target_link_libraries(test-plugin-verdict-detect PRIVATE Qt6::Core)

add_executable(test-target-queue target-queue.cpp ../src/core/queue.cpp ../src/core/queue.h)
target_include_directories(test-target-queue PRIVATE ../src/core)
target_link_libraries(test-target-queue PRIVATE Qt6::Core)
add_test(NAME target-queue COMMAND test-target-queue)

add_executable(test-target-forwarding target-forwarding.cpp
    ../src/core/singleinstance.cpp ../src/core/singleinstance.h
    ../src/core/target.cpp ../src/core/target.h)
target_include_directories(test-target-forwarding PRIVATE ../src/core)
target_link_libraries(test-target-forwarding PRIVATE Qt6::Network)
add_test(NAME target-forwarding COMMAND test-target-forwarding)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    qt_add_executable(test-background-effect
        background-effect.cpp ../src/core/backdrop.h
        ../src/linux/backgroundeffect.cpp ../src/linux/backgroundeffect.h)
    qt6_generate_wayland_protocol_client_sources(test-background-effect
        FILES ${WAYLAND_PROTOCOLS_BGFX_PATH}/staging/ext-background-effect/ext-background-effect-v1.xml)
    target_include_directories(test-background-effect PRIVATE
        ../src/core ../src/linux ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(test-background-effect PRIVATE Qt6::GuiPrivate Qt6::Quick Qt6::WaylandClient)
    add_test(NAME background-effect COMMAND test-background-effect)
endif()

add_executable(test-settings-persistence
    settings-persistence.cpp ../src/core/settings.cpp ../src/core/settings.h)
target_include_directories(test-settings-persistence PRIVATE ../src/core)
target_link_libraries(test-settings-persistence PRIVATE Qt6::Core)
add_test(NAME settings-persistence COMMAND test-settings-persistence)

add_executable(test-settings-controls
    settings-controls.cpp ../src/core/settings.cpp ../src/core/settings.h
    ../src/core/settingsaction.cpp ../src/core/settingsaction.h)
target_include_directories(test-settings-controls PRIVATE ../src/core)
target_link_libraries(test-settings-controls PRIVATE Qt6::Quick)
add_test(NAME settings-controls COMMAND test-settings-controls "${CMAKE_SOURCE_DIR}/ui")
set_tests_properties(settings-controls PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(test-lists-dir lists-dir.cpp)
if(NOT APPLE)
    target_compile_definitions(test-lists-dir PRIVATE
        LUCH_INSTALLED_LISTS_DIR="${LUCH_INSTALLED_LISTS_DIR}")
endif()
target_link_libraries(test-lists-dir PRIVATE luch-urlclean-engine)
add_test(NAME lists-dir COMMAND test-lists-dir)

add_executable(test-launcher launcher.cpp
    ../src/core/launcher.cpp ../src/core/launcher.h ../src/core/focustoken.h)
target_include_directories(test-launcher PRIVATE ../src/core)
target_link_libraries(test-launcher PRIVATE Qt6::Gui)
add_test(NAME launcher COMMAND test-launcher)

add_test(NAME make-icns
    COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/make-icns.sh" "${CMAKE_SOURCE_DIR}")

if(APPLE)
    find_program(QML_TEST_RUNNER qmltestrunner
        HINTS "${Qt6_DIR}/../../../bin" NO_DEFAULT_PATH REQUIRED)
    add_test(NAME qml
        COMMAND "${QML_TEST_RUNNER}" -input "${CMAKE_CURRENT_SOURCE_DIR}/qml"
                -import "${CMAKE_SOURCE_DIR}/ui")
    set_tests_properties(qml PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_test(NAME mac-bundle-inspect
        COMMAND "${CMAKE_COMMAND}" "-DLUCH=$<TARGET_FILE:luch>"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/inspect-home"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/mac-bundle-inspect.cmake")

    add_test(NAME mac-bundle-plist
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/mac-bundle-plist.sh"
                "$<TARGET_BUNDLE_DIR:luch>")

    add_executable(test-mac-browsers mac-browsers.cpp
        ../src/core/backdrop.h
        ../src/core/browserregistry.cpp ../src/core/browserregistry.h
        ../src/core/config.cpp ../src/core/config.h
        ../src/core/focustoken.h
        ../src/core/pickerwindow.cpp ../src/core/pickerwindow.h
        ../src/mac/pickerwindow_mac.mm
        ../src/mac/browserregistry_mac.mm
        ../src/mac/bundleiconprovider.mm
        ../src/mac/launcher_mac.mm
        ../src/mac/platform_mac.cpp)
    set_target_properties(test-mac-browsers PROPERTIES OBJCXX_STANDARD 20)
    target_include_directories(test-mac-browsers PRIVATE ../src/core ../src/mac)
    target_link_libraries(test-mac-browsers PRIVATE
        Qt6::Quick "${APPKIT_FRAMEWORK}" "${COREGRAPHICS_FRAMEWORK}")
    add_test(NAME mac-browsers COMMAND test-mac-browsers "${CMAKE_SOURCE_DIR}/ui")
    set_tests_properties(mac-browsers PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(test-mac-picker-position mac-picker-position.cpp
        ../src/mac/pickerwindow_mac.mm)
    set_target_properties(test-mac-picker-position PROPERTIES OBJCXX_STANDARD 20)
    target_include_directories(test-mac-picker-position PRIVATE ../src/core ../src/mac)
    target_link_libraries(test-mac-picker-position PRIVATE Qt6::Quick "${APPKIT_FRAMEWORK}")
    add_test(NAME mac-picker-position COMMAND test-mac-picker-position)

    add_executable(test-mac-tray-icon mac-tray-icon.cpp
        ../src/mac/bundleiconprovider.mm ../src/mac/platform_mac.cpp)
    qt_add_resources(test-mac-tray-icon "mac-tray-test" PREFIX "/Luch"
        BASE "${CMAKE_SOURCE_DIR}"
        FILES ../assets/luch-tray-18.png ../assets/luch-tray-36.png)
    set_target_properties(test-mac-tray-icon PROPERTIES OBJCXX_STANDARD 20)
    target_include_directories(test-mac-tray-icon PRIVATE ../src/core ../src/mac)
    target_link_libraries(test-mac-tray-icon PRIVATE Qt6::Quick "${APPKIT_FRAMEWORK}")
    add_test(NAME mac-tray-icon COMMAND test-mac-tray-icon)
    set_tests_properties(mac-tray-icon PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(test-mac-backdrop mac-backdrop.cpp
        ../src/core/backdrop.h ../src/mac/backdrop_mac.mm)
    set_target_properties(test-mac-backdrop PROPERTIES OBJCXX_STANDARD 20)
    target_include_directories(test-mac-backdrop PRIVATE ../src/core ../src/mac)
    target_link_libraries(test-mac-backdrop PRIVATE
        Qt6::Gui "${APPKIT_FRAMEWORK}" "${COREGRAPHICS_FRAMEWORK}")
    add_test(NAME mac-backdrop COMMAND test-mac-backdrop)

    add_executable(test-mac-open-requests mac-open-requests.cpp
        ../src/core/openrequests.cpp ../src/core/openrequests.h
        ../src/mac/openrequests_mac.mm)
    set_target_properties(test-mac-open-requests PROPERTIES OBJCXX_STANDARD 20)
    target_include_directories(test-mac-open-requests PRIVATE ../src/core ../src/mac)
    target_link_libraries(test-mac-open-requests PRIVATE Qt6::Gui "${APPKIT_FRAMEWORK}")
    add_test(NAME mac-open-requests COMMAND test-mac-open-requests)
    set_tests_properties(mac-open-requests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(test-mac-default-handler mac-default-handler.cpp
        ../src/mac/setdefault_mac.mm)
    set_target_properties(test-mac-default-handler PROPERTIES OBJCXX_STANDARD 20)
    target_include_directories(test-mac-default-handler PRIVATE ../src/core ../src/mac)
    target_link_libraries(test-mac-default-handler PRIVATE Qt6::Core "${APPKIT_FRAMEWORK}")
    add_test(NAME mac-default-handler COMMAND test-mac-default-handler)

    add_test(NAME mac-bundle-check
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/mac-bundle-check.sh" "${CMAKE_SOURCE_DIR}")
    add_test(NAME mac-package
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/mac-package.sh"
                "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}")
endif()

# Verification plugins — built but never installed. Each exercises one
# contract: socket-probe proves the offline sandbox; delay-unwrap
# proves the async contract (picker before slices, late payloadUpdated).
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

# Sources that the tests of one concern share.
if(WIN32)
    set(luch_storage_source ../src/windows/storage_win.cpp
        ../src/windows/nativepath_win.cpp ../src/windows/nativepath_win.h)
    set(luch_detach_source ../src/windows/pickerprocess_win.cpp)
    set(luch_runtime_sources ../src/windows/runtimepaths_win.cpp
        ../src/windows/useridentity_win.cpp ../src/windows/useridentity_win.h)
    set(luch_channel_source ../src/windows/channel_win.cpp)
    set(luch_running_tray_sources
        ../src/core/lineexchange.cpp ../src/core/lineexchange.h
        ../src/windows/runningtray_win.cpp ../src/windows/runningtray_win.h
        ${luch_channel_source} ${luch_runtime_sources})
    set(luch_registration_sources
        ../src/windows/registration_win.cpp ../src/windows/registration_win.h
        ../src/windows/setdefault_win.cpp ../src/windows/setdefault_win.h)
    set(luch_launch_sources
        ../src/windows/launcher_win.cpp ../src/windows/launcher_win.h
        ../src/windows/program_win.cpp ../src/windows/program_win.h)
else()
    set(luch_storage_source ../src/posix/storage_posix.cpp)
    set(luch_detach_source ../src/posix/pickerprocess_posix.cpp)
    set(luch_runtime_sources ../src/posix/runtimepaths_posix.cpp)
    set(luch_channel_source ../src/posix/channel_posix.cpp)
endif()
if(APPLE)
    set(luch_picker_platform_sources
        ../src/core/centeredwindow.cpp ../src/mac/pickerwindow_mac.mm)
elseif(WIN32)
    set(luch_picker_platform_sources
        ../src/core/centeredwindow.cpp ../src/windows/pickerwindow_win.cpp
        ../src/windows/desktopwatch_win.cpp ../src/windows/desktopwatch_win.h)
else()
    set(luch_picker_platform_sources ../src/linux/pickerwindow_linux.cpp)
endif()
set(luch_json_sources ../src/core/atomicjson.cpp ../src/core/storage.h
    ${luch_storage_source})
set(luch_settings_sources ${luch_json_sources}
    ../src/core/settings.cpp ../src/core/settings.h)
set(luch_channel_sources
    ../src/core/lineexchange.cpp ../src/core/lineexchange.h
    ../src/core/singleinstance.cpp ../src/core/singleinstance.h ../src/core/target.cpp
    ${luch_channel_source} ${luch_runtime_sources})
set(luch_launcher_sources ../src/core/focustoken.h
    ../src/core/launcher.cpp ../src/core/launcher.h
    ../src/core/launcherbackend.cpp ../src/core/launchrequest.cpp
    ../src/core/openrequests.cpp ../src/core/openrequests.h
    ../src/core/pickersession.cpp ../src/core/pickersession.h
    ../src/core/queue.cpp ../src/core/queue.h)

add_executable(test-target-queue target-queue.cpp ../src/core/queue.cpp ../src/core/queue.h)
target_include_directories(test-target-queue PRIVATE ../src/core)
target_link_libraries(test-target-queue PRIVATE Qt6::Core)
add_test(NAME target-queue COMMAND test-target-queue)

add_executable(test-settings-persistence settings-persistence.cpp file-faults.h
    ../src/core/config.cpp ../src/core/config.h ${luch_settings_sources})
target_include_directories(test-settings-persistence PRIVATE ../src/core)
target_link_libraries(test-settings-persistence PRIVATE Qt6::Core Qt6::Test)
add_test(NAME settings-persistence COMMAND test-settings-persistence)

add_executable(test-setting-toggle setting-toggle.cpp
    ../src/core/settingtoggle.cpp ${luch_settings_sources})
target_include_directories(test-setting-toggle PRIVATE ../src/core)
target_link_libraries(test-setting-toggle PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME setting-toggle COMMAND test-setting-toggle)

add_executable(test-tray-menu tray-menu.cpp ../src/core/traymenu.cpp
    ../src/core/settingtoggle.cpp ${luch_settings_sources})
target_include_directories(test-tray-menu PRIVATE ../src/core)
target_link_libraries(test-tray-menu PRIVATE Qt6::Widgets Qt6::Test)
if(APPLE)
    target_sources(test-tray-menu PRIVATE ../src/core/defaultbrowserentry.cpp
        ../src/mac/setdefault_mac.mm ../src/mac/tray_mac.cpp)
    set_target_properties(test-tray-menu PROPERTIES OBJCXX_STANDARD 20)
    target_link_libraries(test-tray-menu PRIVATE "${APPKIT_FRAMEWORK}")
elseif(WIN32)
    target_sources(test-tray-menu PRIVATE ../src/core/defaultbrowserentry.cpp
        ../src/windows/tray_win.cpp ${luch_registration_sources})
else()
    target_sources(test-tray-menu PRIVATE ../src/linux/tray_linux.cpp)
endif()
add_test(NAME tray-menu COMMAND test-tray-menu)

add_executable(test-default-entry default-entry.cpp ../src/core/defaultbrowserentry.cpp)
target_include_directories(test-default-entry PRIVATE ../src/core)
target_link_libraries(test-default-entry PRIVATE Qt6::Widgets Qt6::Test)
add_test(NAME default-entry COMMAND test-default-entry)

add_executable(test-start-mode start-mode.cpp ../src/core/startmode.cpp)
target_include_directories(test-start-mode PRIVATE ../src/core)
target_link_libraries(test-start-mode PRIVATE Qt6::Core Qt6::Test)
add_test(NAME start-mode COMMAND test-start-mode)

add_executable(test-tray-lock tray-lock.cpp ../src/core/traylock.cpp
    ${luch_runtime_sources})
target_include_directories(test-tray-lock PRIVATE ../src/core)
target_link_libraries(test-tray-lock PRIVATE Qt6::Core Qt6::Test)
add_test(NAME tray-lock COMMAND test-tray-lock)

add_executable(test-tray-process tray-process.cpp)
target_compile_definitions(test-tray-process PRIVATE
    LUCH_EXECUTABLE="$<TARGET_FILE:luch>")
target_link_libraries(test-tray-process PRIVATE Qt6::Core Qt6::Test)
add_dependencies(test-tray-process luch)
add_test(NAME tray-process COMMAND test-tray-process)

add_executable(test-settings-reopen settings-reopen.cpp
    ../src/core/settingswindow.cpp ${luch_settings_sources})
target_include_directories(test-settings-reopen PRIVATE ../src/core)
target_compile_definitions(test-settings-reopen PRIVATE
    SETTINGS_QML="${CMAKE_SOURCE_DIR}/ui/SettingsWindow.qml")
target_link_libraries(test-settings-reopen PRIVATE Qt6::Quick Qt6::Test)
if(APPLE)
    target_sources(test-settings-reopen PRIVATE ../src/mac/settingswindow_mac.mm)
    target_link_libraries(test-settings-reopen PRIVATE "${APPKIT_FRAMEWORK}")
elseif(WIN32)
    target_sources(test-settings-reopen PRIVATE ../src/windows/settingswindow_win.cpp)
else()
    target_sources(test-settings-reopen PRIVATE ../src/linux/settingswindow_linux.cpp)
endif()
add_test(NAME settings-reopen COMMAND test-settings-reopen)

add_executable(test-lists-dir lists-dir.cpp)
if(LUCH_INSTALLED_LISTS_DIR)
    target_compile_definitions(test-lists-dir PRIVATE
        LUCH_INSTALLED_LISTS_DIR="${LUCH_INSTALLED_LISTS_DIR}")
endif()
target_link_libraries(test-lists-dir PRIVATE luch-urlclean-engine)
add_test(NAME lists-dir COMMAND test-lists-dir)

add_executable(test-effective-tld effective-tld.cpp)
target_link_libraries(test-effective-tld PRIVATE luch-urlclean-engine Qt6::Test)
add_test(NAME effective-tld COMMAND test-effective-tld)

add_executable(test-url-cleaner url-cleaner.cpp)
target_compile_definitions(test-url-cleaner PRIVATE
    BUNDLED_LISTS_DIR="${CMAKE_SOURCE_DIR}/assets/lists")
target_link_libraries(test-url-cleaner PRIVATE luch-urlclean-engine Qt6::Test)
add_test(NAME url-cleaner COMMAND test-url-cleaner)

# Loads the components from ui/ as plain files, so no module build is needed.
add_executable(test-qml qml-runner.cpp ../src/core/urltools.cpp ../src/core/urltools.h)
target_include_directories(test-qml PRIVATE ../src/core)
target_compile_definitions(test-qml PRIVATE
    QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/qml")
target_link_libraries(test-qml PRIVATE
    Qt6::Quick Qt6::QuickTest luch-urlclean-engine)
function(luch_add_qml_test name file)
    add_test(NAME ${name} COMMAND test-qml
        -input "${CMAKE_CURRENT_SOURCE_DIR}/qml/${file}")
    set_tests_properties(${name} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LUCH_LISTS_DIR=${CMAKE_SOURCE_DIR}/assets/lists")
endfunction()
luch_add_qml_test(picker-geometry tst_PickerGeometry.qml)
luch_add_qml_test(visual-finish tst_VisualFinish.qml)
luch_add_qml_test(icon-resolver tst_IconResolver.qml)
luch_add_qml_test(settings-switches tst_SettingsWindow.qml)
luch_add_qml_test(host-split tst_HostSplit.qml)
luch_add_qml_test(url-display tst_UrlDisplay.qml)
luch_add_qml_test(launch-errors tst_LaunchErrors.qml)

# Starts the real binary: only that proves the window is packaged.
add_executable(test-settings-window settings-window.cpp)
target_compile_definitions(test-settings-window PRIVATE
    LUCH_EXECUTABLE="$<TARGET_FILE:luch>")
target_link_libraries(test-settings-window PRIVATE Qt6::Core Qt6::Test)
add_dependencies(test-settings-window luch)
add_test(NAME settings-window COMMAND test-settings-window)

add_executable(test-picker-arguments picker-arguments.cpp)
target_compile_definitions(test-picker-arguments PRIVATE
    LUCH_EXECUTABLE="$<TARGET_FILE:luch>")
target_link_libraries(test-picker-arguments PRIVATE Qt6::Core Qt6::Test)
add_dependencies(test-picker-arguments luch)
add_test(NAME picker-arguments COMMAND test-picker-arguments)

# Presses Escape in the real binary, where no desktop delivers keys.
add_library(test-escape-key MODULE escape-key.cpp)
set_target_properties(test-escape-key PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qt-plugins/generic")
target_link_libraries(test-escape-key PRIVATE Qt6::Gui)
add_executable(test-picker-exit picker-exit.cpp)
target_compile_definitions(test-picker-exit PRIVATE
    LUCH_EXECUTABLE="$<TARGET_FILE:luch>"
    QT_PLUGINS_DIR="${CMAKE_CURRENT_BINARY_DIR}/qt-plugins")
target_link_libraries(test-picker-exit PRIVATE Qt6::Core Qt6::Test)
add_dependencies(test-picker-exit luch test-escape-key)
add_test(NAME picker-exit COMMAND test-picker-exit)

add_executable(test-open-requests open-requests.cpp
    ../src/core/openrequests.cpp ../src/core/openrequests.h)
target_include_directories(test-open-requests PRIVATE ../src/core)
target_link_libraries(test-open-requests PRIVATE Qt6::Core Qt6::Test)
add_test(NAME open-requests COMMAND test-open-requests)

add_executable(test-picker-process picker-process.cpp
    ../src/core/pickerprocess.cpp ../src/core/pickerprocess.h
    ${luch_detach_source})
target_include_directories(test-picker-process PRIVATE ../src/core)
target_link_libraries(test-picker-process PRIVATE Qt6::Core Qt6::Test)
add_test(NAME picker-process COMMAND test-picker-process)
set_tests_properties(open-requests picker-process PROPERTIES TIMEOUT 60)

add_executable(test-launch-request launch-request.cpp ../src/core/launchrequest.cpp)
target_include_directories(test-launch-request PRIVATE ../src/core)
target_link_libraries(test-launch-request PRIVATE Qt6::Core Qt6::Test)
add_test(NAME launch-request COMMAND test-launch-request)

add_executable(test-launcher-requests launcher-requests.cpp recording-backend.h
    ${luch_launcher_sources})
target_include_directories(test-launcher-requests PRIVATE ../src/core)
target_link_libraries(test-launcher-requests PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME launcher-requests COMMAND test-launcher-requests)

add_executable(test-empty-focus-token empty-focus-token.cpp
    ../src/core/emptyfocustoken.h ../src/core/focustoken.h)
target_include_directories(test-empty-focus-token PRIVATE ../src/core)
target_link_libraries(test-empty-focus-token PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME empty-focus-token COMMAND test-empty-focus-token)

# The platform's own parts behind the shared interfaces.
add_executable(test-launcher-commands launcher-commands.cpp ${luch_launcher_sources})
add_executable(test-picker-window picker-window.cpp
    ../src/core/pickerwindow.cpp ../src/core/pickerwindow.h
    ${luch_picker_platform_sources})
add_executable(test-picker-focus picker-focus.cpp recording-backend.h
    ../src/core/focusloss.h
    ../src/core/pickerwindow.cpp ../src/core/pickerwindow.h ${luch_launcher_sources})
target_include_directories(test-picker-focus PRIVATE ../src/core)
target_link_libraries(test-picker-focus PRIVATE Qt6::Quick Qt6::Test)
add_test(NAME picker-focus COMMAND test-picker-focus)
add_executable(test-target-forwarding target-forwarding.cpp channel-state.h
    ${luch_channel_sources})
add_executable(test-plugin-restrictions plugin-restrictions.cpp
    ../src/core/augmentationpipeline.cpp ../src/core/augmentationpipeline.h
    ../src/core/worker/inetworker.cpp ../src/core/worker/inetworker.h
    ../src/core/worker/offlineworker.cpp ../src/core/worker/offlineworker.h
    ../src/core/worker/workerrunner.h)
target_link_libraries(test-launcher-commands PRIVATE Qt6::Gui Qt6::Test)
target_link_libraries(test-picker-window PRIVATE Qt6::Quick Qt6::Test)
target_link_libraries(test-target-forwarding PRIVATE Qt6::Network Qt6::Test)
target_link_libraries(test-plugin-restrictions PRIVATE Qt6::Core Qt6::Test)
if(APPLE)
    target_sources(test-launcher-commands PRIVATE
        ../src/mac/launcher_mac.mm ../src/mac/openrequests_mac.mm)
    target_sources(test-target-forwarding PRIVATE ../src/mac/singleinstance_mac.cpp)
    target_sources(test-plugin-restrictions PRIVATE ../src/mac/networksandbox_mac.cpp)
    foreach(target test-launcher-commands test-picker-window)
        set_target_properties(${target} PROPERTIES OBJCXX_STANDARD 20)
        target_link_libraries(${target} PRIVATE
            "${APPKIT_FRAMEWORK}" "${COREGRAPHICS_FRAMEWORK}")
    endforeach()
elseif(WIN32)
    target_sources(test-launcher-commands PRIVATE
        ${luch_launch_sources}
        ../src/windows/commandline_win.cpp ../src/windows/openrequests_win.cpp
        ../src/windows/registration_win.cpp ../src/windows/registration_win.h
        ${luch_running_tray_sources})
    target_link_libraries(test-launcher-commands PRIVATE Qt6::Network)
    target_sources(test-target-forwarding PRIVATE ../src/windows/singleinstance_win.cpp)
    target_sources(test-plugin-restrictions PRIVATE ../src/windows/networksandbox_win.cpp)
else()
    target_sources(test-launcher-commands PRIVATE ../src/linux/launcher_linux.cpp)
    target_sources(test-target-forwarding PRIVATE ../src/linux/singleinstance_dbus.cpp)
    target_sources(test-plugin-restrictions PRIVATE ../src/linux/networksandbox_linux.cpp)
    foreach(target test-launcher-commands test-picker-window)
        target_link_libraries(${target} PRIVATE LayerShellQt::Interface)
    endforeach()
    target_link_libraries(test-launcher-commands PRIVATE Qt6::WaylandClient)
    target_link_libraries(test-target-forwarding PRIVATE Qt6::DBus)
    target_compile_definitions(test-target-forwarding PRIVATE LUCH_TEST_DBUS)
    target_link_libraries(test-plugin-restrictions PRIVATE PkgConfig::SECCOMP)
endif()
foreach(target test-launcher-commands test-picker-window
               test-target-forwarding test-plugin-restrictions)
    target_include_directories(${target} PRIVATE ../src ../src/core)
endforeach()
target_compile_definitions(test-plugin-restrictions PRIVATE
    VERDICT_LIBRARY="$<TARGET_FILE:test-plugin-verdict-detect>"
    VERDICT_MANIFEST="${CMAKE_CURRENT_SOURCE_DIR}/plugins/verdict-detect/verdictdetectplugin.json"
    DELAY_LIBRARY="$<TARGET_FILE:test-plugin-delay-unwrap>"
    DELAY_MANIFEST="${CMAKE_CURRENT_SOURCE_DIR}/plugins/delay-unwrap/delayunwrapplugin.json")
add_dependencies(test-plugin-restrictions
    test-plugin-verdict-detect test-plugin-delay-unwrap)
add_test(NAME launcher-commands COMMAND test-launcher-commands)
add_test(NAME picker-window COMMAND test-picker-window)
add_test(NAME plugin-restrictions COMMAND test-plugin-restrictions)
# One pair of processes per route: without a bus, or on a private session bus.
add_test(NAME target-forwarding-socket COMMAND test-target-forwarding)
set_tests_properties(target-forwarding-socket PROPERTIES
    ENVIRONMENT "LUCH_TEST_ROUTE=socket")

add_executable(test-socket-handoff socket-handoff.cpp channel-state.h
    ${luch_channel_sources})
target_include_directories(test-socket-handoff PRIVATE ../src/core)
target_link_libraries(test-socket-handoff PRIVATE Qt6::Network Qt6::Test)
add_test(NAME socket-handoff COMMAND test-socket-handoff)
set_tests_properties(socket-handoff PROPERTIES TIMEOUT 60)

add_executable(test-channel-owner channel-owner.cpp ../src/core/lineexchange.cpp
    ../src/core/singleinstance.cpp ../src/core/singleinstance.h ../src/core/target.cpp)
target_include_directories(test-channel-owner PRIVATE ../src/core)
target_link_libraries(test-channel-owner PRIVATE Qt6::Network Qt6::Test)
add_test(NAME channel-owner COMMAND test-channel-owner)

set_tests_properties(setting-toggle tray-menu default-entry settings-reopen PROPERTIES
    ENVIRONMENT QT_QPA_PLATFORM=offscreen)
set_tests_properties(launch-request launcher-requests launcher-commands picker-window picker-focus
    PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen TIMEOUT 60)
set_tests_properties(plugin-restrictions PROPERTIES TIMEOUT 60)

# Shell scripts for maintainers, which only run on Linux and macOS.
if(NOT WIN32)
    add_test(NAME make-icns
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/make-icns.sh" "${CMAKE_SOURCE_DIR}")
    add_test(NAME make-ico
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/make-ico.sh" "${CMAKE_SOURCE_DIR}")
    add_test(NAME release-files
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/release-files-test.sh" "${CMAKE_SOURCE_DIR}")
endif()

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

    find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
    add_test(NAME target-forwarding-dbus
        COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:test-target-forwarding>)

    add_executable(test-browser-precedence browser-precedence.cpp
        ${luch_json_sources}
        ../src/core/browserregistry.cpp ../src/core/browserregistry.h
        ../src/core/config.cpp ../src/core/config.h
        ../src/linux/browserregistry_linux.cpp)
    target_include_directories(test-browser-precedence PRIVATE ../src/core)
    target_link_libraries(test-browser-precedence PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME browser-precedence COMMAND test-browser-precedence)

    add_executable(test-set-default set-default.cpp)
    target_include_directories(test-set-default PRIVATE ../src/linux)
    target_compile_definitions(test-set-default PRIVATE
        LUCH_EXECUTABLE="$<TARGET_FILE:luch>"
        XDG_MIME_STAND_IN="${CMAKE_CURRENT_SOURCE_DIR}/xdg-mime-stand-in.sh")
    target_link_libraries(test-set-default PRIVATE Qt6::Core Qt6::Test)
    add_dependencies(test-set-default luch)
    add_test(NAME set-default COMMAND test-set-default)

    # The Qt generator writes into the directory, not the target, so the
    # activation protocol is generated once and shared by its consumers.
    add_library(test-activation-protocol STATIC)
    qt6_generate_wayland_protocol_client_sources(test-activation-protocol
        FILES ${WAYLAND_PROTOCOLS_PATH}/staging/xdg-activation/xdg-activation-v1.xml)
    target_include_directories(test-activation-protocol PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(test-activation-protocol PUBLIC Qt6::WaylandClient)

    # The requester against a private compositor end, so only this test needs the
    # server library and header.
    pkg_check_modules(WAYLAND_SERVER REQUIRED IMPORTED_TARGET wayland-server)
    set(activation_server_header
        "${CMAKE_CURRENT_BINARY_DIR}/xdg-activation-v1-server-protocol.h")
    add_custom_command(OUTPUT "${activation_server_header}"
        COMMAND Wayland::Scanner server-header
                "${WAYLAND_PROTOCOLS_PATH}/staging/xdg-activation/xdg-activation-v1.xml"
                "${activation_server_header}"
        DEPENDS "${WAYLAND_PROTOCOLS_PATH}/staging/xdg-activation/xdg-activation-v1.xml"
        VERBATIM)
    add_executable(test-xdg-activation xdg-activation.cpp
        ../src/linux/xdgactivation.cpp ../src/linux/xdgactivation.h ../src/core/focustoken.h "${activation_server_header}")
    target_include_directories(test-xdg-activation PRIVATE ../src/core ../src/linux)
    target_link_libraries(test-xdg-activation PRIVATE
        test-activation-protocol Qt6::GuiPrivate Qt6::Test PkgConfig::WAYLAND_SERVER)
    add_test(NAME xdg-activation COMMAND test-xdg-activation)
    set_tests_properties(xdg-activation PROPERTIES
        ENVIRONMENT QT_QPA_PLATFORM=offscreen TIMEOUT 60)

    # Qt's own Wayland clipboard against a private compositor end.
    find_package(Threads REQUIRED)
    add_executable(test-clipboard-order clipboard-order.cpp
        ${luch_launcher_sources} ../src/linux/launcher_linux.cpp)
    target_include_directories(test-clipboard-order PRIVATE ../src ../src/core)
    target_link_libraries(test-clipboard-order PRIVATE
        LayerShellQt::Interface Qt6::Gui Qt6::Test Qt6::WaylandClient
        PkgConfig::WAYLAND_SERVER Threads::Threads)
    add_test(NAME clipboard-order COMMAND test-clipboard-order)
    set_tests_properties(clipboard-order PROPERTIES TIMEOUT 60 ENVIRONMENT
        "QT_QPA_PLATFORM=wayland;QT_WAYLAND_DONT_CHECK_SHELL_INTEGRATION=1")

    add_executable(test-launch-routing launch-routing.cpp
        ../src/core/launchrequest.cpp ../src/linux/launchroute.cpp)
    target_include_directories(test-launch-routing PRIVATE ../src/core ../src/linux)
    target_link_libraries(test-launch-routing PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME launch-routing COMMAND test-launch-routing)

    # Fake browsers on a private session bus and in scratch profile directories.
    add_executable(test-transport-protocols transport-protocols.cpp recording-backend.h
        ${luch_launcher_sources}
        ../src/linux/chromiumsocket.cpp ../src/linux/chromiumsocket.h
        ../src/linux/chromiumtransport.cpp ../src/linux/chromiumtransport.h
        ../src/linux/dbustransport.cpp ../src/linux/dbustransport.h
        ../src/linux/launchroute.cpp
        ../src/linux/transport_linux.cpp ../src/linux/transport_linux.h
        ../src/linux/xdgactivation.cpp ../src/linux/xdgactivation.h)
    target_include_directories(test-transport-protocols PRIVATE ../src/core ../src/linux)
    target_link_libraries(test-transport-protocols PRIVATE
        test-activation-protocol Qt6::DBus Qt6::GuiPrivate Qt6::Test Threads::Threads)
    add_test(NAME transport-protocols COMMAND ${DBUS_RUN_SESSION} --
        $<TARGET_FILE:test-transport-protocols>)
    set_tests_properties(transport-protocols PROPERTIES
        ENVIRONMENT QT_QPA_PLATFORM=offscreen)

    add_executable(test-no-session-bus no-session-bus.cpp
        ../src/linux/dbustransport.cpp ../src/linux/dbustransport.h
        ../src/core/launchrequest.cpp)
    target_include_directories(test-no-session-bus PRIVATE ../src/core ../src/linux)
    target_link_libraries(test-no-session-bus PRIVATE Qt6::DBus Qt6::Test)
    add_test(NAME no-session-bus COMMAND test-no-session-bus)
    set_tests_properties(no-session-bus PROPERTIES
        ENVIRONMENT DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent/luch-test-bus)
    set_tests_properties(launch-routing transport-protocols no-session-bus
        PROPERTIES TIMEOUT 60)
endif()

# Where Luch itself chooses the place of the picker.
if(APPLE OR WIN32)
    add_executable(test-picker-position picker-position.cpp
        ../src/core/centeredwindow.h ${luch_picker_platform_sources})
    target_include_directories(test-picker-position PRIVATE ../src/core)
    target_link_libraries(test-picker-position PRIVATE Qt6::Quick)
    if(APPLE)
        set_target_properties(test-picker-position PROPERTIES OBJCXX_STANDARD 20)
        target_link_libraries(test-picker-position PRIVATE
            "${APPKIT_FRAMEWORK}" "${COREGRAPHICS_FRAMEWORK}")
    endif()
    add_test(NAME picker-position COMMAND test-picker-position)
    if(WIN32) # where each screen has a scale of its own
        add_test(NAME picker-position-scaled COMMAND test-picker-position 144)
    endif()
endif()

if(APPLE)
    add_test(NAME mac-bundle-inspect
        COMMAND "${CMAKE_COMMAND}" "-DLUCH=$<TARGET_FILE:luch>"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/inspect-home"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/bundled-inspect.cmake")

    add_test(NAME mac-bundle-plist
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/mac-bundle-plist.sh"
                "$<TARGET_BUNDLE_DIR:luch>")

    add_executable(test-mac-browsers mac-browsers.cpp
        ${luch_json_sources} ../src/core/backdrop.h
        ../src/core/browserregistry.cpp ../src/core/browserregistry.h
        ../src/core/config.cpp ../src/core/config.h
        ../src/core/focustoken.h
        ../src/core/launcherbackend.cpp ../src/core/launchrequest.cpp
        ../src/core/pickerwindow.cpp ../src/core/pickerwindow.h
        ${luch_picker_platform_sources}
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

    add_executable(test-mac-user-input mac-user-input.cpp
        ${luch_picker_platform_sources})
    set_target_properties(test-mac-user-input PROPERTIES OBJCXX_STANDARD 20)
    target_include_directories(test-mac-user-input PRIVATE ../src/core ../src/mac)
    target_link_libraries(test-mac-user-input PRIVATE
        Qt6::Quick Qt6::Test "${APPKIT_FRAMEWORK}" "${COREGRAPHICS_FRAMEWORK}")
    add_test(NAME mac-user-input COMMAND test-mac-user-input)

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
    target_link_libraries(test-mac-open-requests PRIVATE
        Qt6::Gui "${APPKIT_FRAMEWORK}" "-framework ApplicationServices")
    add_test(NAME mac-open-requests COMMAND test-mac-open-requests)
    set_tests_properties(mac-open-requests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(test-mac-default-handler mac-default-handler.cpp
        ../src/mac/setdefault_mac.mm)
    set_target_properties(test-mac-default-handler PROPERTIES OBJCXX_STANDARD 20)
    target_include_directories(test-mac-default-handler PRIVATE ../src/core ../src/mac)
    target_link_libraries(test-mac-default-handler PRIVATE Qt6::Core "${APPKIT_FRAMEWORK}")
    add_test(NAME mac-default-handler COMMAND test-mac-default-handler)
    set_tests_properties(mac-default-handler PROPERTIES TIMEOUT 60)

    add_test(NAME mac-bundle-check
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/mac-bundle-check.sh" "${CMAKE_SOURCE_DIR}")
    add_test(NAME mac-package
        COMMAND /bin/sh "${CMAKE_CURRENT_SOURCE_DIR}/mac-package.sh"
                "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}")
endif()

if(WIN32)
    add_test(NAME win-bundled-inspect
        COMMAND "${CMAKE_COMMAND}" "-DLUCH=$<TARGET_FILE:luch>"
                "-DWORK=${CMAKE_CURRENT_BINARY_DIR}/inspect-home"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/bundled-inspect.cmake")

    add_executable(test-win-command-line win-command-line.cpp
        ../src/windows/commandline_win.cpp ../src/windows/commandline_win.h
        ../src/windows/registration_win.cpp ../src/windows/registration_win.h)
    add_executable(test-win-console win-console.cpp)
    add_executable(test-win-resources win-resources.cpp)
    foreach(name command-line console resources)
        target_compile_definitions(test-win-${name} PRIVATE
            LUCH_EXECUTABLE="$<TARGET_FILE:luch>" LUCH_VERSION="${PROJECT_VERSION}")
        target_link_libraries(test-win-${name} PRIVATE Qt6::Core Qt6::Test)
        add_dependencies(test-win-${name} luch)
    endforeach()
    target_link_libraries(test-win-resources PRIVATE version)

    add_executable(test-win-channel win-channel.cpp
        ${luch_channel_source} ${luch_runtime_sources})
    target_link_libraries(test-win-channel PRIVATE Qt6::Network Qt6::Test)

    add_executable(test-win-link-order win-link-order.cpp
        ../src/windows/linkorder_win.cpp ../src/windows/linkorder_win.h
        ../src/windows/useridentity_win.cpp ../src/windows/useridentity_win.h)
    target_link_libraries(test-win-link-order PRIVATE Qt6::Gui Qt6::Test)

    # Has its own answers about the channel.
    add_executable(test-win-running-tray win-running-tray.cpp
        ../src/core/lineexchange.cpp ../src/core/lineexchange.h
        ../src/windows/runningtray_win.cpp ../src/windows/runningtray_win.h)
    target_link_libraries(test-win-running-tray PRIVATE Qt6::Network Qt6::Test)

    add_executable(test-win-native-path win-native-path.cpp
        ../src/windows/nativepath_win.cpp ../src/windows/nativepath_win.h)
    target_link_libraries(test-win-native-path PRIVATE Qt6::Core Qt6::Test)

    add_executable(test-win-picker-input win-picker-input.cpp
        ../src/windows/desktopwatch_win.cpp ../src/windows/desktopwatch_win.h)
    target_link_libraries(test-win-picker-input PRIVATE Qt6::Quick Qt6::Test)

    add_executable(test-win-backdrop win-backdrop.cpp ../src/core/backdrop.h
        ../src/windows/backdrop_win.cpp ../src/windows/backdrop_win.h)
    target_link_libraries(test-win-backdrop PRIVATE Qt6::Quick Qt6::Test)

    # The only test on a real desktop. It skips itself where there is none.
    add_executable(test-win-desktop win-desktop.cpp win-other-app.h
        ../src/core/pickerwindow.cpp ../src/core/pickerwindow.h
        ${luch_picker_platform_sources})
    target_compile_definitions(test-win-desktop PRIVATE
        LUCH_EXECUTABLE="$<TARGET_FILE:luch>")
    target_link_libraries(test-win-desktop PRIVATE Qt6::Quick Qt6::Test)
    add_dependencies(test-win-desktop luch)

    add_executable(test-win-registration win-registration.cpp win-registry.h
        ${luch_registration_sources})
    add_executable(test-win-set-default win-set-default.cpp win-registry.h
        ${luch_registration_sources})
    add_executable(test-win-tray win-tray.cpp win-registry.h
        ../src/core/traylock.cpp
        ../src/windows/registration_win.cpp ../src/windows/registration_win.h
        ${luch_running_tray_sources})
    target_link_libraries(test-win-tray PRIVATE Qt6::Network)
    foreach(name registration set-default tray)
        target_compile_definitions(test-win-${name} PRIVATE
            LUCH_EXECUTABLE="$<TARGET_FILE:luch>")
        target_link_libraries(test-win-${name} PRIVATE Qt6::Gui Qt6::Test)
        add_dependencies(test-win-${name} luch)
    endforeach()

    # Stands in for a browser and writes down how it was started.
    add_executable(test-win-link-recorder win-link-recorder.cpp)

    add_executable(test-win-program win-program.cpp win-recorded-launch.h
        ${luch_launcher_sources} ${luch_launch_sources})
    add_executable(test-win-launcher win-launcher.cpp win-recorded-launch.h
        ../src/core/emptyfocustoken.h ${luch_launcher_sources} ${luch_launch_sources})
    add_executable(test-win-clipboard win-clipboard.cpp
        ${luch_launcher_sources} ${luch_launch_sources})
    target_link_libraries(test-win-clipboard PRIVATE Qt6::Gui Qt6::Test)
    add_executable(test-win-app-icon win-app-icon.cpp win-made-icon.h
        ../src/windows/appicon_win.cpp ../src/windows/appicon_win.h
        ../src/windows/appiconprovider_win.cpp ../src/windows/appiconprovider_win.h)
    target_link_libraries(test-win-app-icon PRIVATE Qt6::Quick)
    target_compile_definitions(test-win-app-icon PRIVATE
        LUCH_EXECUTABLE="$<TARGET_FILE:luch>" UI_DIRECTORY="${CMAKE_SOURCE_DIR}/ui")
    add_dependencies(test-win-app-icon luch)
    add_executable(test-win-browsers win-browsers.cpp win-made-icon.h win-recorded-launch.h
        ${luch_json_sources} ${luch_launcher_sources} ${luch_launch_sources}
        ../src/core/browserregistry.cpp ../src/core/browserregistry.h
        ../src/core/config.cpp ../src/core/config.h
        ../src/windows/appicon_win.cpp ../src/windows/appicon_win.h
        ../src/windows/appiconprovider_win.cpp ../src/windows/appiconprovider_win.h
        ../src/windows/browserregistry_win.cpp
        ../src/windows/installedbrowsers_win.cpp ../src/windows/installedbrowsers_win.h)
    target_link_libraries(test-win-browsers PRIVATE Qt6::Quick shlwapi)
    foreach(name program launcher app-icon browsers)
        target_compile_definitions(test-win-${name} PRIVATE
            LINK_RECORDER="$<TARGET_FILE:test-win-link-recorder>")
        target_link_libraries(test-win-${name} PRIVATE Qt6::Gui Qt6::Test)
        add_dependencies(test-win-${name} test-win-link-recorder)
    endforeach()

    foreach(name command-line console resources channel native-path picker-input
                 backdrop desktop registration set-default running-tray tray program
                 launcher clipboard app-icon browsers link-order)
        target_include_directories(test-win-${name} PRIVATE ../src/core ../src/windows)
        add_test(NAME win-${name} COMMAND test-win-${name})
        set_tests_properties(win-${name} PROPERTIES TIMEOUT 120)
    endforeach()

    set_tests_properties(win-backdrop PROPERTIES
        ENVIRONMENT QT_QPA_PLATFORM=offscreen)
    set_tests_properties(win-desktop PROPERTIES RUN_SERIAL TRUE)

    # The packaging scripts need PowerShell 7, which does not come with Windows.
    find_program(PWSH pwsh)
    if(PWSH)
        add_library(test-win-package-probe SHARED win-package-probe.c)
        target_link_libraries(test-win-package-probe PRIVATE version delayimp)
        target_link_options(test-win-package-probe PRIVATE /DELAYLOAD:version.dll)
        add_test(NAME win-package
            COMMAND "${PWSH}" -NoProfile -File "${CMAKE_CURRENT_SOURCE_DIR}/win-package.ps1"
                    "${CMAKE_SOURCE_DIR}" "${CMAKE_BINARY_DIR}"
                    "$<TARGET_FILE:test-win-package-probe>")
        set_tests_properties(win-package PROPERTIES TIMEOUT 120)
    else()
        message(STATUS "No PowerShell 7: the packaging scripts are not tested")
    endif()

    # The programs find Qt's libraries, and the offscreen platform finds fonts.
    # Without a console window, Qt would report only to a debugger.
    get_property(luch_tests DIRECTORY PROPERTY TESTS)
    foreach(name IN LISTS luch_tests)
        # No Luch that a test starts registers itself for the account it runs in.
        set_property(TEST ${name} APPEND PROPERTY
            ENVIRONMENT "LUCH_REGISTRY_KEY=Software\\Luch-Tests"
                        "QT_QPA_FONTDIR=${CMAKE_SOURCE_DIR}/assets/fonts"
                        "QT_FORCE_STDERR_LOGGING=1")
        set_property(TEST ${name} APPEND PROPERTY ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:$<SHELL_PATH:$<TARGET_FILE_DIR:Qt6::Core>>")
    endforeach()
endif()

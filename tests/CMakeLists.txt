# Verification plugins — built but never installed. Each exercises one
# contract: socket-probe proves the offline sandbox; delay-unwrap
# proves the async contract (picker before slices, late payloadUpdated).
add_library(test-plugin-socket-probe MODULE
    plugins/socket-probe/socketprobeplugin.cpp
    plugins/socket-probe/socketprobeplugin.h
)
set_target_properties(test-plugin-socket-probe PROPERTIES
    PREFIX "" OUTPUT_NAME "socket-probe")
target_include_directories(test-plugin-socket-probe PRIVATE
    ${CMAKE_SOURCE_DIR}/src/pluginapi)
target_link_libraries(test-plugin-socket-probe PRIVATE Qt6::Core)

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

add_executable(test-target-queue target-queue.cpp ../src/queue.cpp ../src/queue.h)
target_include_directories(test-target-queue PRIVATE ../src)
target_link_libraries(test-target-queue PRIVATE Qt6::Core)
add_test(NAME target-queue COMMAND test-target-queue)

qt_add_executable(test-background-effect
    background-effect.cpp ../src/backgroundeffect.cpp ../src/backgroundeffect.h)
qt6_generate_wayland_protocol_client_sources(test-background-effect
    FILES ${WAYLAND_PROTOCOLS_BGFX_PATH}/staging/ext-background-effect/ext-background-effect-v1.xml)
target_include_directories(test-background-effect PRIVATE ../src ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(test-background-effect PRIVATE Qt6::GuiPrivate Qt6::Quick Qt6::WaylandClient)
add_test(NAME background-effect COMMAND test-background-effect)

add_executable(test-settings-persistence settings-persistence.cpp
    ../src/atomicjson.cpp ../src/config.cpp ../src/config.h
    ../src/settings.cpp ../src/settings.h)
target_include_directories(test-settings-persistence PRIVATE ../src)
target_link_libraries(test-settings-persistence PRIVATE Qt6::Core Qt6::Test)
add_test(NAME settings-persistence COMMAND test-settings-persistence)

add_executable(test-setting-toggle setting-toggle.cpp
    ../src/atomicjson.cpp ../src/settings.cpp ../src/settings.h
    ../src/settingtoggle.cpp)
target_include_directories(test-setting-toggle PRIVATE ../src)
target_link_libraries(test-setting-toggle PRIVATE Qt6::Gui Qt6::Test)
add_test(NAME setting-toggle COMMAND test-setting-toggle)
set_tests_properties(setting-toggle PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Loads the components from ui/ as plain files, so no module build is needed.
add_executable(test-qml qml-runner.cpp ../src/urltools.cpp ../src/urltools.h)
target_include_directories(test-qml PRIVATE ../src)
target_compile_definitions(test-qml PRIVATE
    LUCH_INSTALLED_LISTS_DIR="${CMAKE_SOURCE_DIR}/assets/lists"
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

add_executable(test-effective-tld effective-tld.cpp)
target_link_libraries(test-effective-tld PRIVATE luch-urlclean-engine Qt6::Test)
add_test(NAME effective-tld COMMAND test-effective-tld)

add_executable(test-browser-precedence browser-precedence.cpp
    ../src/atomicjson.cpp ../src/browserregistry.cpp ../src/browserregistry.h
    ../src/config.cpp ../src/config.h)
target_include_directories(test-browser-precedence PRIVATE ../src)
target_link_libraries(test-browser-precedence PRIVATE Qt6::Core Qt6::Test)
add_test(NAME browser-precedence COMMAND test-browser-precedence)

# One pair of processes per route: a private session bus, or no bus at all.
add_executable(test-target-forwarding target-forwarding.cpp
    ../src/singleinstance.cpp ../src/singleinstance.h ../src/target.cpp)
target_include_directories(test-target-forwarding PRIVATE ../src)
target_link_libraries(test-target-forwarding PRIVATE
    Qt6::Core Qt6::DBus Qt6::Network Qt6::Test)
find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)
add_test(NAME target-forwarding-dbus
    COMMAND ${DBUS_RUN_SESSION} -- $<TARGET_FILE:test-target-forwarding>)
add_test(NAME target-forwarding-socket COMMAND test-target-forwarding)
set_tests_properties(target-forwarding-socket PROPERTIES
    ENVIRONMENT "LUCH_TEST_ROUTE=socket")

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
    ../src/xdgactivation.cpp ../src/xdgactivation.h "${activation_server_header}")
target_include_directories(test-xdg-activation PRIVATE ../src)
target_link_libraries(test-xdg-activation PRIVATE
    test-activation-protocol Qt6::GuiPrivate Qt6::Test PkgConfig::WAYLAND_SERVER)
add_test(NAME xdg-activation COMMAND test-xdg-activation)
set_tests_properties(xdg-activation PROPERTIES
    ENVIRONMENT QT_QPA_PLATFORM=offscreen TIMEOUT 60)

add_executable(test-launch-request launch-request.cpp
    ../src/launchrequest.cpp ../src/launchrequest.h)
target_include_directories(test-launch-request PRIVATE ../src)
target_link_libraries(test-launch-request PRIVATE Qt6::Core Qt6::Test)
add_test(NAME launch-request COMMAND test-launch-request)

add_executable(test-launcher-requests launcher-requests.cpp
    ../src/chromiumsocket.cpp ../src/chromiumsocket.h
    ../src/chromiumtransport.cpp ../src/chromiumtransport.h
    ../src/dbustransport.cpp ../src/dbustransport.h
    ../src/launcher.cpp ../src/launcher.h
    ../src/launchrequest.cpp ../src/launchrequest.h
    ../src/pickersession.cpp ../src/pickersession.h
    ../src/queue.cpp ../src/queue.h
    ../src/xdgactivation.cpp ../src/xdgactivation.h)
target_include_directories(test-launcher-requests PRIVATE ../src)
target_link_libraries(test-launcher-requests PRIVATE
    test-activation-protocol Qt6::DBus Qt6::GuiPrivate Qt6::Test)
add_test(NAME launcher-requests COMMAND test-launcher-requests)

add_executable(test-picker-window picker-window.cpp
    ../src/pickerwindow.cpp ../src/pickerwindow.h)
target_include_directories(test-picker-window PRIVATE ../src)
target_link_libraries(test-picker-window PRIVATE
    LayerShellQt::Interface Qt6::Quick Qt6::Test)
add_test(NAME picker-window COMMAND test-picker-window)

set_tests_properties(launch-request launcher-requests picker-window
    PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen TIMEOUT 60)

add_executable(test-launch-routing launch-routing.cpp
    ../src/launchrequest.cpp ../src/launchrequest.h)
target_include_directories(test-launch-routing PRIVATE ../src)
target_link_libraries(test-launch-routing PRIVATE Qt6::Core Qt6::Test)
add_test(NAME launch-routing COMMAND test-launch-routing)

# Fake browsers on a private session bus and in scratch profile directories.
find_package(Threads REQUIRED)
add_executable(test-transport-protocols transport-protocols.cpp
    ../src/chromiumsocket.cpp ../src/chromiumsocket.h
    ../src/chromiumtransport.cpp ../src/chromiumtransport.h
    ../src/dbustransport.cpp ../src/dbustransport.h
    ../src/launcher.cpp ../src/launcher.h
    ../src/launchrequest.cpp ../src/launchrequest.h
    ../src/pickersession.cpp ../src/pickersession.h
    ../src/queue.cpp ../src/queue.h
    ../src/xdgactivation.cpp ../src/xdgactivation.h)
target_include_directories(test-transport-protocols PRIVATE ../src)
target_link_libraries(test-transport-protocols PRIVATE
    test-activation-protocol Qt6::DBus Qt6::GuiPrivate Qt6::Test Threads::Threads)
add_test(NAME transport-protocols COMMAND ${DBUS_RUN_SESSION} --
    $<TARGET_FILE:test-transport-protocols>)

add_executable(test-no-session-bus no-session-bus.cpp
    ../src/dbustransport.cpp ../src/dbustransport.h ../src/launchrequest.cpp)
target_include_directories(test-no-session-bus PRIVATE ../src)
target_link_libraries(test-no-session-bus PRIVATE Qt6::DBus Qt6::Test)
add_test(NAME no-session-bus COMMAND test-no-session-bus)
set_tests_properties(no-session-bus PROPERTIES
    ENVIRONMENT DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent/luch-test-bus)

set_tests_properties(transport-protocols PROPERTIES
    ENVIRONMENT QT_QPA_PLATFORM=offscreen)
set_tests_properties(launch-routing transport-protocols no-session-bus
    PROPERTIES TIMEOUT 60)

add_executable(test-plugin-restrictions plugin-restrictions.cpp
    ../src/augmentationpipeline.cpp ../src/augmentationpipeline.h
    ../src/worker/inetworker.cpp ../src/worker/inetworker.h
    ../src/worker/offlineworker.cpp ../src/worker/offlineworker.h
    ../src/worker/workerrunner.h)
target_include_directories(test-plugin-restrictions PRIVATE ../src)
target_compile_definitions(test-plugin-restrictions PRIVATE
    LUCH_INSTALLED_PLUGINS_DIR="/nonexistent/luch-plugins"
    VERDICT_LIBRARY="$<TARGET_FILE:test-plugin-verdict-detect>"
    VERDICT_MANIFEST="${CMAKE_CURRENT_SOURCE_DIR}/plugins/verdict-detect/verdictdetectplugin.json"
    DELAY_LIBRARY="$<TARGET_FILE:test-plugin-delay-unwrap>"
    DELAY_MANIFEST="${CMAKE_CURRENT_SOURCE_DIR}/plugins/delay-unwrap/delayunwrapplugin.json")
target_link_libraries(test-plugin-restrictions PRIVATE
    Qt6::Core Qt6::Test PkgConfig::SECCOMP)
add_dependencies(test-plugin-restrictions
    test-plugin-verdict-detect test-plugin-delay-unwrap)
add_test(NAME plugin-restrictions COMMAND test-plugin-restrictions)
set_tests_properties(plugin-restrictions PROPERTIES TIMEOUT 60)

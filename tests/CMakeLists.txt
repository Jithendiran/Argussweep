if(NOT ARGUSSWEEP_BUILD_APP)
    return()
endif()
function(argussweep_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE ${ARGN} Qt6::Test)
    target_compile_definitions(${name} PRIVATE QT_NO_KEYWORDS)
    add_test(NAME ${name} COMMAND ${name})
endfunction()
argussweep_test(test_base argussweep_core)
argussweep_test(test_collectors argussweep_core)
argussweep_test(test_live argussweep_cli)

argussweep_test(test_processes argussweep_core Qt6::Network)
argussweep_test(test_subscriptions argussweep_service)
argussweep_test(test_media argussweep_service)
argussweep_test(test_bluetooth argussweep_service)
argussweep_test(test_format argussweep_client)
argussweep_test(test_hostile argussweep_client argussweep_core)

# The real programs on a private bus. The helper gets a stand-in for polkit: the installed one has no such switch.
add_executable(helper_with_test_polkit helper_with_test_polkit.cpp)
target_link_libraries(helper_with_test_polkit PRIVATE argussweep_helper)
add_executable(test_bus test_bus.cpp)
target_link_libraries(test_bus PRIVATE argussweep_client Qt6::Test)
add_dependencies(test_bus argussweepd argussweepctl helper_with_test_polkit)
target_compile_definitions(test_bus PRIVATE SERVICE_PROGRAM="$<TARGET_FILE:argussweepd>" HELPER_PROGRAM="$<TARGET_FILE:helper_with_test_polkit>"
    CTL_PROGRAM="$<TARGET_FILE:argussweepctl>")
add_test(NAME test_bus COMMAND dbus-run-session -- $<TARGET_FILE:test_bus>)

# A private bus: the test stands in for systemd there.
add_executable(test_models test_models.cpp)
target_link_libraries(test_models PRIVATE argussweep_app Qt6::Test)
target_compile_definitions(test_models PRIVATE QT_NO_KEYWORDS)
add_test(NAME test_models COMMAND dbus-run-session -- $<TARGET_FILE:test_models>)
set_tests_properties(test_models PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Opens every page of the real app, or clicks through it, and fails on any QML error. Needs a KDE screen:
# tests/run-app-tour.sh starts an invisible one.
enable_language(C)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND REQUIRED IMPORTED_TARGET wayland-client)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)
find_file(FAKE_INPUT_XML plasma-wayland-protocols/fake-input.xml PATHS /usr/share REQUIRED)
add_custom_command(OUTPUT wayland-fake-input-client.h wayland-fake-input.c
    COMMAND ${WAYLAND_SCANNER} client-header ${FAKE_INPUT_XML} wayland-fake-input-client.h
    COMMAND ${WAYLAND_SCANNER} private-code ${FAKE_INPUT_XML} wayland-fake-input.c
    DEPENDS ${FAKE_INPUT_XML} VERBATIM)
add_library(real_pointer STATIC wayland-fake-input.c wayland-fake-input-client.h real_pointer.h)
set_target_properties(real_pointer PROPERTIES AUTOMOC OFF)
target_include_directories(real_pointer PUBLIC ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(real_pointer PUBLIC PkgConfig::WAYLAND)
foreach(name app_tour app_clicks app_states app_steady app_screenshots app_sweep)
    add_executable(${name} ${name}.cpp notification_server.h)
    target_link_libraries(${name} PRIVATE argussweep_app argussweep_appplugin real_pointer Qt6::Test)
endforeach()
target_link_libraries(app_screenshots PRIVATE argussweep_core argussweep_cli)
foreach(name devices processes)
    configure_file(mock/${name}.tsv ${CMAKE_CURRENT_BINARY_DIR}/mock/${name}.tsv COPYONLY)
endforeach()
configure_file(tour-session.sh ${CMAKE_CURRENT_BINARY_DIR}/tour-session.sh COPYONLY)

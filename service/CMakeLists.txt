add_library(argussweep_service STATIC subscriptions.cpp monitor_service.cpp systemd_units.cpp media_streams.cpp bluez.cpp bluetooth_devices.cpp drive_health.cpp)
target_link_libraries(argussweep_service PUBLIC argussweep_bus PRIVATE PkgConfig::PIPEWIRE)
# PipeWire's headers use C constructs that these warnings dislike.
target_compile_options(argussweep_service PRIVATE -Wno-missing-field-initializers -Wno-pedantic)

add_executable(argussweepd main.cpp)
target_link_libraries(argussweepd PRIVATE argussweep_service)
install(TARGETS argussweepd DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})

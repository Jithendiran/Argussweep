# The D-Bus wire format shared by the service and the helper, on systemd's sd-bus.
add_library(argussweep_bus STATIC bus.cpp client_watch.cpp wire.cpp log.cpp)
target_link_libraries(argussweep_bus PUBLIC argussweep_core PkgConfig::SYSTEMD)

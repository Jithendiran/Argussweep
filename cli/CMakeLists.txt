# The live view is a library of its own, so that a test can read what it shows without a terminal.
add_library(argussweep_cli STATIC canvas.cpp canvas.h rows.cpp rows.h pages.cpp pages.h live.cpp live.h draw.cpp terminal.cpp terminal.h)
target_link_libraries(argussweep_cli PUBLIC argussweep_client)

find_package(KF6Config REQUIRED)
add_executable(argussweepctl main.cpp)
target_link_libraries(argussweepctl PRIVATE argussweep_cli KF6::ConfigCore)
install(TARGETS argussweepctl DESTINATION ${CMAKE_INSTALL_BINDIR})

add_executable(argussweepctl main.cpp)
target_link_libraries(argussweepctl PRIVATE argussweep_client)
install(TARGETS argussweepctl DESTINATION ${CMAKE_INSTALL_BINDIR})

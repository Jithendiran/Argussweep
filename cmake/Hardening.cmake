# Compiler settings shared by every target.
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

add_library(argussweep_options INTERFACE)
target_compile_options(argussweep_options INTERFACE
    -Wall -Wextra -Werror -Wshadow -Wnon-virtual-dtor -Woverloaded-virtual -Wimplicit-fallthrough -Wformat=2
    -fstack-protector-strong -fcf-protection)
# Checks bounds of std::vector, std::string_view, std::optional ... at run time: a bug stops the program instead of corrupting memory.
target_compile_definitions(argussweep_options INTERFACE _GLIBCXX_ASSERTIONS)
target_link_options(argussweep_options INTERFACE -Wl,-z,relro,-z,now -Wl,--as-needed)
if(ARGUSSWEEP_SANITIZE)
    target_compile_options(argussweep_options INTERFACE -fsanitize=address,undefined -fno-omit-frame-pointer -fno-sanitize-recover=all)
    target_link_options(argussweep_options INTERFACE -fsanitize=address,undefined)
else()
    target_compile_options(argussweep_options INTERFACE $<$<NOT:$<CONFIG:Debug>>:-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=3>)
endif()
target_include_directories(argussweep_options INTERFACE ${CMAKE_SOURCE_DIR} ${CMAKE_BINARY_DIR}/generated)

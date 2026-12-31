# Reads the computer. Plain C++: no Qt, no D-Bus, no threads, no global state.
add_library(argussweep_core STATIC
    base/file.cpp base/parse.cpp base/pci_names.cpp base/wifi.cpp base/ethernet.cpp base/bluetooth.cpp
    metrics.cpp topics.cpp sampler.cpp
    collectors/cpu.cpp collectors/memory.cpp collectors/memory_modules.cpp collectors/gpu.cpp collectors/npu.cpp collectors/storage.cpp
    collectors/network.cpp collectors/sensors.cpp collectors/power.cpp collectors/usb.cpp collectors/connected.cpp collectors/drive_health.cpp
    collectors/kernel.cpp collectors/interrupts.cpp collectors/system.cpp collectors/cpu_times.cpp collectors/privileged.cpp collectors/common.cpp collectors/link.cpp
    process/handle.cpp process/table.cpp process/details.cpp process/lists.cpp process/sockets.cpp process/memory_reads.cpp process/control.cpp process/app_id.cpp)
target_link_libraries(argussweep_core PUBLIC argussweep_options)
target_compile_options(argussweep_core PRIVATE -Wconversion -Wsign-conversion)

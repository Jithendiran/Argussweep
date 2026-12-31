// The interface every hardware reader implements.
#pragma once
#include "core/metrics.h"
#include "core/topics.h"

#include <string>
#include <vector>

namespace argussweep {

// Where the kernel's files are. Tests point these at a folder with sample files.
struct SystemPaths {
    std::string proc = "/proc";
    std::string sys = "/sys";
    std::string pciIds = "/usr/share/misc/pci.ids";
    std::string amdNames = "/usr/share/libdrm/amdgpu.ids";
    std::string udev = "/run/udev/data";
};

// Something with readings: a processor, one of its threads, a drive, a volume, a sensor ...
struct Device {
    std::string id;      // stays the same between samples, e.g. "disk:nvme0n1"
    std::string kind;    // e.g. "disk", "volume"
    std::string parent;  // id of the device this one is part of, or empty
    std::string name;    // for people
    std::vector<Reading> readings;
};

class Collector {
public:
    Collector() = default;
    virtual ~Collector() = default;
    Collector(const Collector&) = delete;
    Collector& operator=(const Collector&) = delete;

    // The topic a client asks for to get these devices.
    [[nodiscard]] virtual Topic topic() const noexcept = 0;
    // Reads everything once. Missing hardware is not an error: it simply gives no device.
    // `nowSeconds` is a clock that never jumps; rates are calculated with it.
    [[nodiscard]] virtual std::vector<Device> collect(double nowSeconds) = 0;
    // No one is looking any more: close connections. The next collect() opens them again.
    virtual void rest() noexcept {}
};

}  // namespace argussweep

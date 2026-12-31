// How fast the connection of a part can carry data: the limit of the cable, slot or port, not what the part manages.
// PCI Express, SATA, USB and Thunderbolt, each as Linux describes it in sysfs.
#pragma once
#include "core/collector.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace argussweep {

// One speed of a connection, and what kind of connection has it.
struct Link {
    std::string kind;  // "PCIe 4.0 ×4", "SATA 6 Gbit/s", "USB 2.0"
    double bytesPerSecond = 0;
};

struct Links {
    bool present = false;          // the part has such a connection, also when Linux does not say its speed
    std::optional<Link> now, most;  // as it is set up, and the most it can be set to
};

// `folder`: a PCI device. A sleeping one is not asked: that would wake it.
[[nodiscard]] Links pcieLinks(const std::string& folder);
// `folder`: the "device" folder of a SATA drive.
[[nodiscard]] Links sataLinks(const std::string& sys, const std::string& folder);
// The speeds of a USB device in bits per second. `most` only when the device itself says it.
struct UsbSpeeds {
    std::optional<double> now, most;
};
// `folder`: a USB device. Reads "speed", and "bos_descriptors" for the most the device can do.
[[nodiscard]] UsbSpeeds usbSpeeds(const std::string& folder);
// "USB 2.0" for 480 million bits per second.
[[nodiscard]] std::string usbName(double bitsPerSecond);
// The fastest speed named in a device's list of abilities (the file "bos_descriptors"). Never reads outside `bytes`.
[[nodiscard]] std::optional<double> usbAbility(std::string_view bytes, unsigned lanes);
// `folder`: a Thunderbolt or USB4 device.
[[nodiscard]] Links thunderboltLinks(const std::string& folder);
// The connection of a drive, `folder` being its place in /sys/block: NVMe, SATA or USB, told by the way to it.
[[nodiscard]] Links driveLinks(const std::string& sys, const std::string& folder);
// The readings link.speed and link.speed.max with their kinds; nothing for a part without such a connection.
void appendLinks(std::vector<Reading>& readings, const Links& links);

}  // namespace argussweep

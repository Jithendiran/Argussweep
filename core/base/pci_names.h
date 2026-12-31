// Human names for PCI devices, from the pci.ids file of the system.
#pragma once
#include <string>
#include <string_view>

namespace argussweep {

// `vendor` and `device` as in sysfs ("0x1002"). Falls back to "PCI 1002:15bf" when the name is unknown.
[[nodiscard]] std::string pciName(const std::string& idsFile, std::string_view vendor, std::string_view device);

// The name a graphics card is sold under ("AMD Radeon 740M"), from the list of AMD's driver. The list goes by device and
// revision, and new revisions are often missing; then `processor`, the processor's full name, tells which of the names
// for this device it is ("... w/ Radeon 740M Graphics"). Empty when neither says it.
[[nodiscard]] std::string amdGraphicsName(const std::string& namesFile, std::string_view device, std::string_view revision, std::string_view processor);

}  // namespace argussweep

// Small pieces shared by several hardware readers.
#pragma once
#include "core/collector.h"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace argussweep {

inline constexpr double kMilli = 1e-3;
inline constexpr double kMicro = 1e-6;

// The sensor folder (hwmon) that belongs to a device's sysfs folder, however deep the driver put it. Empty: none.
[[nodiscard]] std::string hwmonFolder(const std::string& sys, const std::string& deviceFolder);
// Its first temperature in °C.
[[nodiscard]] std::optional<double> hwmonTemperature(const std::string& sys, const std::string& deviceFolder);
// value * scale from a file with one number.
[[nodiscard]] std::optional<double> readScaled(const std::string& path, double scale);
// Driver, kernel module and address of a device, from its sysfs folder: the same three readings for every kind of hardware.
void appendIdentity(std::vector<Reading>& readings, const std::string& deviceFolder);
// The word in brackets in "always [madvise] never", the way Linux shows a choice. Empty: none.
[[nodiscard]] std::string chosenWord(std::string_view choices);
// "some avg10" of a /proc/pressure file, in percent.
[[nodiscard]] std::optional<double> pressurePercent(const std::string& path);
// part / whole in percent; nothing when one is not known or the whole is 0.
[[nodiscard]] std::optional<double> percentOf(std::optional<double> part, std::optional<double> whole);

// One line of /proc/meminfo, in bytes.
[[nodiscard]] std::optional<double> memoryField(std::string_view meminfo, std::string_view key);
// One line of /proc/vmstat: "name 123".
[[nodiscard]] std::optional<std::uint64_t> vmstatField(std::string_view vmstat, std::string_view key);
// The memory Linux itself uses, in bytes, and its parts. Nothing is counted twice.
struct KernelMemory {
    std::optional<double> total;       // all parts below together
    std::optional<double> freeable;    // lists of files and folders, given back when programs need memory
    std::optional<double> objects;     // everything else Linux keeps about programs, files and connections
    std::optional<double> drivers;     // large buffers and the drivers themselves
    std::optional<double> pageTables;  // where each program's memory is
    std::optional<double> stacks;      // one for every thread
    std::optional<double> perCpu;      // copies for each processor thread
};
// Adds the parts up from the text of /proc/meminfo.
[[nodiscard]] KernelMemory kernelMemory(std::string_view meminfo);

// Drops state of devices that were unplugged: keeps only the keys in `seen`.
template <typename Map, typename Seen>
void forgetMissing(Map& map, const Seen& seen)
{
    std::erase_if(map, [&](const auto& item) { return !seen.contains(item.first); });
}

}  // namespace argussweep

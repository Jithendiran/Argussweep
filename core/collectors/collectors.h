// Creates the hardware readers. The rest of the program only knows the Collector interface.
#pragma once
#include "core/collector.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace argussweep {

// Modules and a summary from udev's database entry of the firmware ("+dmi:id"). Nothing from a text without them.
[[nodiscard]] std::vector<Device> memoryModules(std::string_view database);

// What a drive says about its own health (SMART), as far as it says it.
// One line of the drive's own table of values.
struct DriveValue {
    enum class Unit { Count, Seconds, Celsius, Bytes };
    unsigned id = 0;  // the ATA attribute number; 0 for NVMe
    std::string name;
    Unit unit = Unit::Count;
    double number = 0;
    std::optional<int> score, limit;  // ATA: the drive's own score, and where it says it fails
};
struct DriveSmart {
    bool read = false;  // the values below are real; false: not read yet
    bool nvme = false;
    bool failing = false;                   // ATA: the drive predicts its own failure
    std::vector<std::string> warnings;      // NVMe: what it warns about
    std::optional<std::uint64_t> attributesFailing, badSectors, powerOnSeconds, powerCycles, mediaErrors, writtenBytes, readBytes;
    std::optional<std::uint64_t> uncorrectable, reallocated, pending, unreadable, cableErrors, unsafeShutdowns;
    std::optional<double> lifeLeft, spare, celsius;  // percent, percent, degrees
    std::string selfTest;  // the drive's word: "success", "aborted" ...
    std::string firmware;  // in full: Linux's own file cuts it short for SATA drives
    std::vector<DriveValue> values;
};
// Takes the counts from the table of a SATA drive.
void countAtaValues(const std::string& model, DriveSmart& smart);
// The device "health:NAME" of the drive "disk:NAME".
[[nodiscard]] Device driveHealth(const std::string& disk, const DriveSmart& smart);
// One device for each line of the drive's table, part of "health:NAME".
[[nodiscard]] std::vector<Device> driveValues(const std::string& disk, const DriveSmart& smart);

// One function for each line of hardware.def: std::unique_ptr<Collector> makeCpuCollector(const SystemPaths&) ...
#define ARGUSSWEEP_HARDWARE(name) [[nodiscard]] std::unique_ptr<Collector> make##name##Collector(const SystemPaths& paths);
#include "core/collectors/hardware.def"
#undef ARGUSSWEEP_HARDWARE

// All of them, in the order of hardware.def.
[[nodiscard]] std::vector<std::unique_ptr<Collector>> makeHardwareCollectors(const SystemPaths& paths);

}  // namespace argussweep

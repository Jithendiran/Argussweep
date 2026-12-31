// The "cpu" lines of /proc/stat: what processors spent their time on.
#pragma once
#include "core/metrics.h"

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string_view>

namespace argussweep {

// Columns of such a line. guest time is already part of user time.
enum CpuColumn : std::size_t { kUser, kNice, kSystem, kIdle, kIoWait, kIrq, kSoftIrq, kSteal, kCpuColumns };
using CpuTicks = std::array<std::uint64_t, kCpuColumns>;

// Shares of the time between two readings, in percent.
struct CpuShares {
    double busy = 0, user = 0;
    double system = 0;      // Linux working for programs
    double interrupts = 0;  // Linux answering devices
    double ioWait = 0;
    // All the time Linux itself worked.
    [[nodiscard]] double kernel() const noexcept { return system + interrupts; }
};

// `line` without the name at its start.
[[nodiscard]] std::optional<CpuTicks> parseCpuTicks(std::string_view line) noexcept;
// The shares of the time from `before` to `now`; nothing when no time has passed.
[[nodiscard]] std::optional<CpuShares> sharesBetween(const CpuTicks& before, const CpuTicks& now) noexcept;

// One of the shares as a reading, for example &CpuShares::busy.
template <typename Part>
[[nodiscard]] Reading shareReading(MetricId metric, const std::optional<CpuShares>& shares, Part part)
{
    return shares ? Reading::number(metric, std::invoke(part, *shares)) : Reading::missing(metric, Status::Waiting);
}

}  // namespace argussweep

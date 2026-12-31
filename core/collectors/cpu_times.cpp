#include "core/collectors/cpu_times.h"

#include "core/base/parse.h"
#include "core/constants.h"

namespace argussweep {

std::optional<CpuTicks> parseCpuTicks(std::string_view line) noexcept
{
    CpuTicks ticks{};
    for (std::uint64_t& value : ticks) {
        const auto number = parseNumber<std::uint64_t>(nextWord(line));
        if (!number)
            return std::nullopt;
        value = *number;
    }
    return ticks;
}

std::optional<CpuShares> sharesBetween(const CpuTicks& before, const CpuTicks& now) noexcept
{
    std::array<double, kCpuColumns> delta{};
    double total = 0;
    for (std::size_t i = 0; i < kCpuColumns; ++i) {
        // iowait and idle can go back a little on some processors: count that as nothing.
        delta[i] = now[i] > before[i] ? static_cast<double>(now[i] - before[i]) : 0.0;
        total += delta[i];
    }
    if (total <= 0)
        return std::nullopt;
    const double scale = kPercent / total;
    return CpuShares{(total - delta[kIdle] - delta[kIoWait]) * scale, (delta[kUser] + delta[kNice]) * scale, delta[kSystem] * scale,
                     (delta[kIrq] + delta[kSoftIrq]) * scale, delta[kIoWait] * scale};
}

}  // namespace argussweep

// Which devices and timers interrupt the processor most, from /proc/interrupts.
#pragma once
#include "core/collector.h"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace argussweep {

class InterruptSources {
public:
    // The sources that asked most often since the last call, busiest first; nothing the first time and after a long gap.
    // `text` is the whole of /proc/interrupts.
    [[nodiscard]] std::vector<Device> update(std::string_view text, double nowSeconds);
    // Forgets the last reading and gives its memory back.
    void clear() noexcept { before_.clear(); }

private:
    using Counts = std::vector<std::uint64_t>;  // one for each processor thread
    std::map<std::string, Counts, std::less<>> before_;
    double beforeTime_ = 0;
};

}  // namespace argussweep

// How much data a process fetches from memory modules (RAM), counted by the processor itself.
#pragma once
#include "core/base/unique_fd.h"

#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace argussweep {

// What to count on a processor: every one of these events is one cache line of 64 bytes fetched from RAM.
struct MemoryEvents {
    std::vector<std::uint64_t> codes;
    bool operator==(const MemoryEvents&) const = default;
};
// The events of this processor, from the text of /proc/cpuinfo. Nothing for a processor whose events were not compared
// with a known amount of data yet: a guess would show false numbers.
[[nodiscard]] std::optional<MemoryEvents> memoryEvents(std::string_view cpuinfo);

enum class CountError { Denied, Unsupported, Ended };

// The counters of one process: of the threads it has now, and by itself of every thread it starts later.
class MemoryReads {
public:
    // Starts counting. `taskFolder`: /proc/PID/task. `room`: how many files may still be opened.
    [[nodiscard]] static std::expected<MemoryReads, CountError> open(const std::string& taskFolder, const MemoryEvents& events, std::size_t room);
    // Bytes fetched since open(). Never goes back.
    [[nodiscard]] std::uint64_t bytes();
    // How many files it keeps open.
    [[nodiscard]] std::size_t files() const noexcept { return counters_.size(); }

private:
    struct Counter {
        UniqueFd file;
        std::uint64_t events = 0, wanted = 0, counted = 0;  // of the last reading; the last two are times
    };
    std::vector<Counter> counters_;
    double lines_ = 0;
};

// Lets this program open more files, one for each counter, as far as the system allows. Returns how many.
std::size_t allowManyFiles();

}  // namespace argussweep

// Limits and timings used by more than one file. Values that belong to one file stay in that file.
#pragma once
#include <chrono>
#include <cstddef>
#include <cstdint>

namespace argussweep {

// How often the computer is read.
inline constexpr std::uint32_t kMinIntervalMs = 500;
inline constexpr std::uint32_t kDefaultIntervalMs = 1000;
inline constexpr std::uint32_t kMaxIntervalMs = 10'000;

// A rate is only meaningful between two nearby readings (not across a suspend or a closed window).
inline constexpr double kMaxRateGapSeconds = 15.0;

// Upper limits for text other programs control. A bigger file is cut off, never read whole.
inline constexpr std::size_t kSmallFileLimit = 64 * 1024;
inline constexpr std::size_t kLargeFileLimit = 1024 * 1024;
inline constexpr std::size_t kMaxProcesses = 32'768;
inline constexpr std::size_t kMaxListRows = 2'000;
inline constexpr std::size_t kMaxTextLength = 4'096;

// Owner names of things that are read a lot less often than every sample.
inline constexpr unsigned kIdentityRefreshSamples = 10;
inline constexpr unsigned kOpenFilesRefreshSamples = 5;

inline constexpr double kPercent = 100.0;
inline constexpr std::uint64_t kKiB = 1024;
inline constexpr std::uint64_t kSectorBytes = 512;  // unit of /sys/block/*/stat and size, whatever the disk's real sector size

}  // namespace argussweep

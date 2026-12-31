// Reading small kernel files (/proc, /sys) with a size limit, and listing folders.
#pragma once
#include "core/base/unique_fd.h"
#include "core/constants.h"

#include <cstdint>
#include <expected>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace argussweep {

// errno of the failed call.
using ReadResult = std::expected<std::string, int>;

// Relative names are looked up from `dir`; AT_FDCWD or an absolute path works as with openat().
[[nodiscard]] ReadResult readFile(int dir, const char* path, std::size_t limit = kSmallFileLimit);
// The same, by absolute path.
[[nodiscard]] ReadResult readFile(const std::string& path, std::size_t limit = kSmallFileLimit);

// Reads into `buffer`, reusing its memory. Returns errno, or 0. For files read hundreds of times per sample.
[[nodiscard]] int readInto(int dir, const char* path, std::string& buffer, std::size_t limit = kSmallFileLimit);

// First line without surrounding blanks; empty when the file is missing or unreadable.
[[nodiscard]] std::string readLine(const std::string& path);
// The number a file holds; nothing when it cannot be read or is not only a number.
[[nodiscard]] std::optional<std::uint64_t> readUnsigned(const std::string& path);
// The same, for numbers that may be negative.
[[nodiscard]] std::optional<std::int64_t> readSigned(const std::string& path);

// Where a link points to; nothing when it cannot be read.
[[nodiscard]] std::optional<std::string> readLink(int dir, const char* path);
// The last part of a link's target, e.g. the driver name behind .../device/driver.
[[nodiscard]] std::string linkName(const std::string& path);

// Calls `visit` for every entry except "." and "..", until it returns false. Returns errno, or 0.
int forEachEntry(int dir, const char* path, const std::function<bool(const char* name)>& visit);
// Sorted names: devices keep their place between two samples.
[[nodiscard]] std::vector<std::string> listFolder(const std::string& path);
// Whether there is a file or folder of this name.
[[nodiscard]] bool exists(const std::string& path);

}  // namespace argussweep

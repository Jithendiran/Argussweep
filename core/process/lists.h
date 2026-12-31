// The long lists of one process: threads, open files, connections, launch settings, limits.
#pragma once
#include "core/process/handle.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace argussweep {

enum class ProcessList : std::uint8_t { Threads, Files, Connections, Environment, Limits };
// The list called "threads", "files", "connections", "environment" or "limits" on the bus. Nothing for other names.
[[nodiscard]] std::optional<ProcessList> processListFromName(std::string_view name) noexcept;

struct TextTable {
    std::vector<std::string> columns;
    std::vector<std::vector<std::string>> rows;  // every row has columns.size() cells
    bool cut = false;                            // there was more than kMaxListRows
};

// Reads one list, at most kMaxListRows rows of it.
[[nodiscard]] std::expected<TextTable, ProcessError> readProcessList(const ProcessHandle& process, ProcessList list);

// "0100007F:1F90" -> "127.0.0.1:8080", as written in /proc/net/tcp and tcp6.
[[nodiscard]] std::string socketAddress(std::string_view hex);

// What an open file is, from the kernel's name for it: a path stays, "socket:[1234]" is "Socket 1234". For people.
[[nodiscard]] std::string openedText(std::string_view target);

}  // namespace argussweep

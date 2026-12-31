// The few things that can be done to a process. Nothing else is possible through the service or the helper.
#pragma once
#include "core/process/handle.h"

#include <optional>
#include <sched.h>
#include <string>
#include <string_view>

namespace argussweep {

enum class ProcessAction : std::uint8_t { Quit, ForceQuit, Pause, Resume, SetPriority, SetThreads };
// The action called "quit", "force-quit", "pause", "resume", "set-priority" or "set-threads" on the bus. Nothing for other
// names.
[[nodiscard]] std::optional<ProcessAction> processActionFromName(std::string_view name) noexcept;

// `argument`: the nice value for SetPriority ("5"), the processor threads for SetThreads ("0-3,6"), otherwise empty.
[[nodiscard]] std::expected<void, ProcessError> controlProcess(const std::string& proc, const ProcessKey& key, ProcessAction action,
                                                               std::string_view argument);

// "0-3,6" -> a processor set. Nothing when it is empty, not a list, or out of range.
[[nodiscard]] std::optional<cpu_set_t> parseCpuList(std::string_view text) noexcept;

}  // namespace argussweep
